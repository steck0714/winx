/* SPDX-License-Identifier: GPL-2.0-only
 * Icosa/Iowa/Aula rail pair. Existing KMDF/GpioClx/VHF mechanisms, separate
 * from Hoag's SIO. UART protocol and calibration provenance is in README.md.
 */
#include <ntddk.h>
#include <ntstrsafe.h>
#include <wdf.h>
#include <acpiioct.h>
#include <gpio.h>
#include <vhf.h>
#include "joycon_protocol.h"

enum { Data=0,Ier,Fifo,Lcr,Mcr,Lsr,Msr,Scratch,Irda };
enum { RxCapacity=1024,TxFifoBytes=36,PollMs=8 };
enum { NeedDetect,DetectWait,LinkActive };
enum { TxPin,DetectPin,ChargePin };
typedef struct JC_DEVICE JC_DEVICE;
typedef struct {
    JC_DEVICE *Device;
    unsigned Index,State;
    volatile ULONG *Uart;
    WDFINTERRUPT Interrupt;
    LARGE_INTEGER Connection[3];
    WDFIOTARGET Gpio[3];
    BOOLEAN Online,RxLost; // Interrupt lock; no MMIO while clocks may be off.
    UCHAR Rx[RxCapacity];
    ULONG RxHead,RxCount;
    JC_STREAM Stream;
    JC_LINK Link;
    ULONGLONG Due,TxBusySince;
    NTSTATUS LastError;
} JC_PORT;
typedef struct {JC_PORT *Port;} JC_INTERRUPT;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(JC_INTERRUPT,JcInterrupt)
#pragma pack(push,1)
typedef struct {UCHAR Id;USHORT Buttons;UCHAR Hat;SHORT Axis[4];} PAD_REPORT;
#pragma pack(pop)
C_ASSERT(sizeof(PAD_REPORT)==12);
struct JC_DEVICE {
    WDFDEVICE Device;
    WDFTIMER Timer;
    KSPIN_LOCK TimerLock;
    BOOLEAN Running,Powered,Delivered;
    VHFHANDLE Vhf;
    PAD_REPORT LastPad;
    JC_PORT Port[2]; // Actual left UART-C, right UART-B.
    ULONG Board,ReportedState;
};
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(JC_DEVICE,JcDevice)
static UCHAR InputDescriptor[]={
    0x05,0x01,0x09,0x05,0xA1,0x01,0x85,0x01,
    0x05,0x09,0x19,0x01,0x29,0x0E,0x15,0x00,0x25,0x01,
    0x75,0x01,0x95,0x0E,0x81,0x02,0x95,0x02,0x81,0x03,
    0x05,0x01,0x09,0x39,0x15,0x00,0x25,0x07,
    0x75,0x04,0x95,0x01,0x81,0x42,0x81,0x03,
    0x09,0x30,0x09,0x31,0x09,0x33,0x09,0x34,
    0x16,0x01,0x80,0x26,0xFF,0x7F,0x75,0x10,0x95,0x04,0x81,0x02,0xC0
};
DRIVER_INITIALIZE DriverEntry;
static EVT_WDF_DRIVER_DEVICE_ADD Add;
static EVT_WDF_DEVICE_PREPARE_HARDWARE Prepare;
static EVT_WDF_DEVICE_RELEASE_HARDWARE Release;
static EVT_WDF_DEVICE_D0_ENTRY EnterD0;
static EVT_WDF_DEVICE_D0_ENTRY_POST_INTERRUPTS_ENABLED Start;
static EVT_WDF_DEVICE_D0_EXIT_PRE_INTERRUPTS_DISABLED Stop;
static EVT_WDF_DEVICE_D0_EXIT ExitD0;
static EVT_WDF_INTERRUPT_ISR Receive;
static EVT_WDF_INTERRUPT_ENABLE Enable;
static EVT_WDF_INTERRUPT_DISABLE Disable;
static EVT_WDF_TIMER Poll;

static ULONG ReadReg(JC_PORT *P,ULONG Reg){return READ_REGISTER_ULONG(P->Uart+Reg);}
static VOID WriteReg(JC_PORT *P,ULONG Reg,ULONG Value){WRITE_REGISTER_ULONG(P->Uart+Reg,Value);}
static ULONGLONG NowMs(VOID){return KeQueryInterruptTime()/10000;}
static NTSTATUS Board(JC_DEVICE *D,ULONG Op,ULONG *Value)
{
    ACPI_EVAL_INPUT_BUFFER_SIMPLE_INTEGER Input={0};
    ACPI_EVAL_OUTPUT_BUFFER Reply={0};
    WDF_MEMORY_DESCRIPTOR In,Out;
    WDF_REQUEST_SEND_OPTIONS Options;
    ULONG_PTR Bytes=0;
    Input.Signature=ACPI_EVAL_INPUT_BUFFER_SIMPLE_INTEGER_SIGNATURE;
    RtlCopyMemory(Input.MethodName,"JPWR",4);Input.IntegerArgument=Op;
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&In,&Input,sizeof(Input));
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&Out,&Reply,sizeof(Reply));
    WDF_REQUEST_SEND_OPTIONS_INIT(&Options,WDF_REQUEST_SEND_OPTION_TIMEOUT|WDF_REQUEST_SEND_OPTION_IGNORE_TARGET_STATE);
    WDF_REQUEST_SEND_OPTIONS_SET_TIMEOUT(&Options,WDF_REL_TIMEOUT_IN_MS(1500));
    NTSTATUS S=WdfIoTargetSendIoctlSynchronously(WdfDeviceGetIoTarget(D->Device),NULL,
        IOCTL_ACPI_EVAL_METHOD,&In,&Out,&Options,&Bytes);
    if(!NT_SUCCESS(S))return S;
    if(Bytes<sizeof(Reply)||Reply.Signature!=ACPI_EVAL_OUTPUT_BUFFER_SIGNATURE||
       Reply.Count!=1||Reply.Argument[0].Type!=ACPI_METHOD_ARGUMENT_INTEGER||
       Reply.Argument[0].DataLength!=sizeof(ULONG))return STATUS_DEVICE_CONFIGURATION_ERROR;
    if(Value)*Value=Reply.Argument[0].Argument;
    else if(Reply.Argument[0].Argument!=1)return STATUS_DEVICE_CONFIGURATION_ERROR;
    return STATUS_SUCCESS;
}
static NTSTATUS OpenPin(JC_PORT *P,unsigned Pin)
{
    WCHAR Text[64];UNICODE_STRING Path;WDF_IO_TARGET_OPEN_PARAMS Open;
    if(P->Gpio[Pin])return STATUS_SUCCESS;
    RtlInitEmptyUnicodeString(&Path,Text,sizeof(Text));
    NTSTATUS S=RtlUnicodeStringPrintf(&Path,L"\\Device\\RESOURCE_HUB\\%016I64x",(ULONG64)P->Connection[Pin].QuadPart);
    if(!NT_SUCCESS(S))return S;
    S=WdfIoTargetCreate(P->Device->Device,WDF_NO_OBJECT_ATTRIBUTES,&P->Gpio[Pin]);
    if(!NT_SUCCESS(S))return S;
    WDF_IO_TARGET_OPEN_PARAMS_INIT_OPEN_BY_NAME(&Open,&Path,Pin==ChargePin?GENERIC_WRITE:GENERIC_READ);
    S=WdfIoTargetOpen(P->Gpio[Pin],&Open);
    if(!NT_SUCCESS(S)){WdfObjectDelete(P->Gpio[Pin]);P->Gpio[Pin]=NULL;}
    return S;
}
static VOID ClosePin(JC_PORT *P,unsigned Pin)
{if(P->Gpio[Pin]){WdfIoTargetClose(P->Gpio[Pin]);WdfObjectDelete(P->Gpio[Pin]);P->Gpio[Pin]=NULL;}}
static NTSTATUS GpioIo(JC_PORT *P,unsigned Pin,UCHAR *Value)
{
    WDF_MEMORY_DESCRIPTOR Data,Out;WDF_REQUEST_SEND_OPTIONS Options;ULONG_PTR Bytes=0;
    UCHAR Echo=0xff;
    if(!P->Gpio[Pin])return STATUS_DEVICE_NOT_READY;
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&Data,Value,sizeof(*Value));
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&Out,&Echo,sizeof(Echo));
    WDF_REQUEST_SEND_OPTIONS_INIT(&Options,WDF_REQUEST_SEND_OPTION_TIMEOUT);
    WDF_REQUEST_SEND_OPTIONS_SET_TIMEOUT(&Options,WDF_REL_TIMEOUT_IN_MS(30));
    NTSTATUS S=WdfIoTargetSendIoctlSynchronously(P->Gpio[Pin],NULL,
        Pin==ChargePin?IOCTL_GPIO_WRITE_PINS:IOCTL_GPIO_READ_PINS,
        Pin==ChargePin?&Data:NULL,Pin==ChargePin?&Out:&Data,&Options,&Bytes);
    if(NT_SUCCESS(S)&&(Bytes!=sizeof(*Value)||(Pin==ChargePin&&Echo!=*Value)))S=STATUS_DEVICE_DATA_ERROR;
    return S;
}
static VOID Submit(JC_DEVICE *D)
{
    JC_PAD Pad;PAD_REPORT Report;HID_XFER_PACKET Xfer;
    if(!D->Vhf)return;
    JcCombine(&D->Port[0].Link,&D->Port[1].Link,&Pad);
    Report.Id=1;Report.Buttons=Pad.buttons;Report.Hat=Pad.hat;
    RtlCopyMemory(Report.Axis,Pad.axis,sizeof(Report.Axis));
    if(D->Delivered&&RtlEqualMemory(&D->LastPad,&Report,sizeof(Report)))return;
    Xfer.reportId=1;Xfer.reportBuffer=(PUCHAR)&Report;Xfer.reportBufferLen=sizeof(Report);
    if(NT_SUCCESS(VhfReadReportSubmit(D->Vhf,&Xfer))){D->LastPad=Report;D->Delivered=TRUE;}
}
static VOID Trace(JC_DEVICE *D)
{
    ULONG State=(ULONG)D->Port[0].Link.phase|((ULONG)D->Port[1].Link.phase<<8)|
        (D->Port[0].Link.calibration<<16)|(D->Port[1].Link.calibration<<20)|(D->Board<<24);
    if(State==D->ReportedState)return;
    D->ReportedState=State;
    WDFKEY Key;
    DECLARE_CONST_UNICODE_STRING(Name,L"JoyConState");
    DECLARE_CONST_UNICODE_STRING(Left,L"JoyConLeftError");
    DECLARE_CONST_UNICODE_STRING(Right,L"JoyConRightError");
    if(NT_SUCCESS(WdfDeviceOpenRegistryKey(D->Device,PLUGPLAY_REGKEY_DEVICE,KEY_SET_VALUE,WDF_NO_OBJECT_ATTRIBUTES,&Key))){
        (VOID)WdfRegistryAssignULong(Key,&Name,State);
        (VOID)WdfRegistryAssignULong(Key,&Left,(ULONG)D->Port[0].LastError);
        (VOID)WdfRegistryAssignULong(Key,&Right,(ULONG)D->Port[1].LastError);
        WdfRegistryClose(Key);
    }
}
static BOOLEAN Receive(WDFINTERRUPT Interrupt,ULONG Message)
{
    JC_PORT *P=JcInterrupt(Interrupt)->Port;
    UNREFERENCED_PARAMETER(Message);
    if(!P->Online||(ReadReg(P,Fifo)&1))return FALSE;
    for(unsigned I=0;I<128;++I){
        ULONG S=ReadReg(P,Lsr);if(S&0x1E)P->RxLost=TRUE;
        if(!(S&1))break;
        UCHAR Byte=(UCHAR)ReadReg(P,Data);
        if(P->RxCount<RxCapacity){P->Rx[(P->RxHead+P->RxCount)%RxCapacity]=Byte;++P->RxCount;}
        else P->RxLost=TRUE;
    }
    return TRUE;
}
static NTSTATUS Enable(WDFINTERRUPT Interrupt,WDFDEVICE Device)
{
    JC_PORT *P=JcInterrupt(Interrupt)->Port;UNREFERENCED_PARAMETER(Device);
    if(P->Online)WriteReg(P,Ier,0x15);return STATUS_SUCCESS;
}
static NTSTATUS Disable(WDFINTERRUPT Interrupt,WDFDEVICE Device)
{
    JC_PORT *P=JcInterrupt(Interrupt)->Port;UNREFERENCED_PARAMETER(Device);
    if(P->Online)WriteReg(P,Ier,0);return STATUS_SUCCESS;
}
static VOID Quiesce(JC_PORT *P)
{
    WdfInterruptAcquireLock(P->Interrupt);
    if(P->Online)WriteReg(P,Ier,0);
    P->Online=FALSE;P->RxHead=P->RxCount=0;P->RxLost=FALSE;
    WdfInterruptReleaseLock(P->Interrupt);
    P->Stream.used=0;
}
static VOID UartInit(JC_PORT *P,BOOLEAN Fast)
{
    WriteReg(P,Lcr,3);WriteReg(P,Ier,0);
    WriteReg(P,Lcr,0x83);WriteReg(P,Data,1);WriteReg(P,Ier,0);
    WriteReg(P,Lcr,Fast?7:3); // High rate uses two stop bits in both sources.
    WriteReg(P,Irda,0xA); // Native rail TX and RTS inversion, not SIO.
    WriteReg(P,Fifo,1);(VOID)ReadReg(P,Scratch);KeStallExecutionProcessor(20);
    WriteReg(P,Mcr,0);KeStallExecutionProcessor(96);
    WriteReg(P,Fifo,0x47);WriteReg(P,Mcr,0x62);
    (VOID)ReadReg(P,Scratch);KeStallExecutionProcessor(3);
}
static VOID Online(JC_PORT *P)
{
    WdfInterruptAcquireLock(P->Interrupt);
    P->RxHead=P->RxCount=0;P->RxLost=FALSE;P->Online=TRUE;
    WriteReg(P,Ier,0x15);
    WdfInterruptReleaseLock(P->Interrupt);
}
static VOID Retry(JC_PORT *P,NTSTATUS Error,ULONGLONG Now)
{
    Quiesce(P);P->Link.sample=false;P->Link.phase=JcFailed;
    P->LastError=Error;P->State=NeedDetect;P->Due=Now+100;P->TxBusySince=0;
}
static NTSTATUS Detect(JC_PORT *P)
{
    Quiesce(P);ClosePin(P,TxPin);
    NTSTATUS S=Board(P->Device,0x30+P->Index,NULL);
    if(!NT_SUCCESS(S))return S;
    UartInit(P,FALSE);
    S=Board(P->Device,0x10+P->Index,NULL);
    if(NT_SUCCESS(S))S=OpenPin(P,TxPin);
    if(!NT_SUCCESS(S))return S;
    UCHAR On=1;S=GpioIo(P,ChargePin,&On);
    if(!NT_SUCCESS(S))return S;
    P->State=DetectWait;P->Due=NowMs()+64;P->Link.phase=JcOff;
    return STATUS_SUCCESS;
}
static BOOLEAN Transmit(JC_PORT *P,const UCHAR *Bytes,unsigned Count)
{
    // Fixed Tegra FIFO is 36 bytes; largest command currently 28. Require
    // both FIFO and shifter empty, then check the real full bit per byte.
    if(!P->Online||!Count||Count>TxFifoBytes||(ReadReg(P,Lsr)&0x60)!=0x60)return FALSE;
    for(unsigned I=0;I<Count;++I){if(ReadReg(P,Lsr)&0x100)return FALSE;WriteReg(P,Data,Bytes[I]);}
    return TRUE;
}
static VOID Pump(JC_PORT *P,ULONGLONG Now)
{
    NTSTATUS S;
    if(P->State==NeedDetect){
        if(Now<P->Due)return;
        S=Detect(P);if(!NT_SUCCESS(S))Retry(P,S,Now);return;
    }
    if(P->State==DetectWait){
        UCHAR Pin=1;if(Now<P->Due)return;
        S=GpioIo(P,DetectPin,&Pin);P->Due=Now+100;
        if(!NT_SUCCESS(S)){Retry(P,S,Now);return;}
        if(Pin&1)return;
        // GpioClx disconnect alone does not restore UART SFIO.
        ClosePin(P,TxPin);S=Board(P->Device,0x20+P->Index,NULL);
        if(!NT_SUCCESS(S)){Retry(P,S,Now);return;}
        P->State=LinkActive;P->TxBusySince=0;Now=NowMs();JcBegin(&P->Link,P->Index==0,Now);Online(P);
    }
    UCHAR Bytes[256];
    for(unsigned Batch=0;Batch<RxCapacity/sizeof(Bytes);++Batch){
        ULONG Count;BOOLEAN Lost;
        WdfInterruptAcquireLock(P->Interrupt);
        Lost=P->RxLost;P->RxLost=FALSE;
        Count=min(P->RxCount,(ULONG)sizeof(Bytes));
        ULONG First=min(Count,RxCapacity-P->RxHead);
        RtlCopyMemory(Bytes,P->Rx+P->RxHead,First);RtlCopyMemory(Bytes+First,P->Rx,Count-First);
        P->RxHead=(P->RxHead+Count)%RxCapacity;P->RxCount-=Count;
        WdfInterruptReleaseLock(P->Interrupt);
        if(Lost){Retry(P,STATUS_DATA_OVERRUN,Now);return;}
        for(ULONG I=0;I<Count;++I)if(JcPush(&P->Stream,Bytes[I]))
            (VOID)JcFrame(&P->Link,P->Stream.bytes,P->Stream.total,Now);
        if(Count<sizeof(Bytes))break;
    }
    if((ReadReg(P,Lsr)&0x60)!=0x60){
        if(!P->TxBusySince)P->TxBusySince=Now;
        if(Now-P->TxBusySince>=300)Retry(P,STATUS_IO_TIMEOUT,Now);
        return;
    }
    P->TxBusySince=0;
    UCHAR Tx[JcMaxTx];unsigned Count;
    enum jc_action Action=JcNext(&P->Link,Now,Tx,&Count);
    if(Action==JcReconnect){Retry(P,STATUS_IO_TIMEOUT,Now);return;}
    if(Action==JcSpeed3M){
        Quiesce(P);S=Board(P->Device,0x32+P->Index,NULL);
        if(NT_SUCCESS(S)){UartInit(P,TRUE);Online(P);}
        JcBaudApplied(&P->Link,NowMs(),NT_SUCCESS(S));
        if(!NT_SUCCESS(S))Retry(P,S,Now);
    }else if(Action==JcSend){
        BOOLEAN Sent=Transmit(P,Tx,Count);JcSent(&P->Link,Now,Sent);
        if(!Sent)Retry(P,STATUS_DEVICE_DATA_ERROR,Now);
    }
}
static VOID Poll(WDFTIMER Timer)
{
    JC_DEVICE *D=JcDevice((WDFDEVICE)WdfTimerGetParentObject(Timer));
    ULONGLONG Now=NowMs();
    Pump(&D->Port[0],Now);Pump(&D->Port[1],Now);Submit(D);Trace(D);
    KIRQL Irql;KeAcquireSpinLock(&D->TimerLock,&Irql);
    if(D->Running)WdfTimerStart(Timer,WDF_REL_TIMEOUT_IN_MS(PollMs));
    KeReleaseSpinLock(&D->TimerLock,Irql);
}
static NTSTATUS RailPowerOff(JC_DEVICE *D)
{
    NTSTATUS First=STATUS_SUCCESS;
    for(unsigned I=0;I<2;++I){
        JC_PORT *P=&D->Port[I];UCHAR Off=0;
        if(P->Gpio[ChargePin]){NTSTATUS S=GpioIo(P,ChargePin,&Off);if(!NT_SUCCESS(S))First=S;}
        // Pull-down plus GpioClx OE release also makes a failed write safe.
        for(unsigned Pin=0;Pin<3;++Pin)ClosePin(P,Pin);
    }
    if(D->Powered){
        NTSTATUS S=Board(D,0,NULL);
        if(NT_SUCCESS(S))D->Powered=FALSE;else First=S;
    }
    return First;
}
static NTSTATUS EnterD0(WDFDEVICE Device,WDF_POWER_DEVICE_STATE Previous)
{
    JC_DEVICE *D=JcDevice(Device);ULONG BoardId=0;
    UNREFERENCED_PARAMETER(Previous);
    NTSTATUS S=Board(D,2,&BoardId);
    if(!NT_SUCCESS(S))return S;
    if(BoardId!=0x4A430000&&BoardId!=0x4A430002&&BoardId!=0x4A430003)return STATUS_DEVICE_CONFIGURATION_ERROR;
    D->Board=BoardId&0xFF;
    // JPWR owns only this ACPI device's UART lease. Reconcile a prior driver
    // instance's incomplete removal before starting a new power epoch.
    S=Board(D,0,NULL);if(!NT_SUCCESS(S))return S;D->Powered=FALSE;
    D->Powered=TRUE; // JPWR may partly execute even if its reply fails.
    S=Board(D,1,NULL);if(!NT_SUCCESS(S))goto Failure;
    for(unsigned I=0;I<2;++I){
        JC_PORT *P=&D->Port[I];UCHAR Off=0;
        P->Online=FALSE;P->RxHead=P->RxCount=0;P->RxLost=FALSE;P->Stream.used=0;
        P->State=NeedDetect;P->Due=0;P->TxBusySince=0;
        RtlZeroMemory(&P->Link,sizeof(P->Link));P->LastError=STATUS_SUCCESS;
        S=OpenPin(P,DetectPin);if(!NT_SUCCESS(S))goto Failure;
        S=OpenPin(P,ChargePin);if(!NT_SUCCESS(S))goto Failure;
        S=GpioIo(P,ChargePin,&Off);if(!NT_SUCCESS(S))goto Failure;
    }
    if(!D->Vhf){
        VHF_CONFIG C;VHF_CONFIG_INIT(&C,WdfDeviceWdmGetDeviceObject(Device),sizeof(InputDescriptor),InputDescriptor);
        S=VhfCreate(&C,&D->Vhf);if(!NT_SUCCESS(S)){D->Vhf=NULL;goto Failure;}
        S=VhfStart(D->Vhf);if(!NT_SUCCESS(S)){VhfDelete(D->Vhf,TRUE);D->Vhf=NULL;goto Failure;}
    }
    D->Delivered=FALSE;Submit(D);return STATUS_SUCCESS;
Failure:
    (VOID)RailPowerOff(D);return S;
}
static NTSTATUS Start(WDFDEVICE Device,WDF_POWER_DEVICE_STATE Previous)
{
    JC_DEVICE *D=JcDevice(Device);KIRQL Irql;UNREFERENCED_PARAMETER(Previous);
    KeAcquireSpinLock(&D->TimerLock,&Irql);D->Running=TRUE;
    WdfTimerStart(D->Timer,WDF_REL_TIMEOUT_IN_MS(1));KeReleaseSpinLock(&D->TimerLock,Irql);
    return STATUS_SUCCESS;
}
static VOID SleepRail(JC_PORT *P)
{
    // Sources send HCI sleep without expecting an ACK. Best effort, bounded
    // by 100ms; a missing controller must not prevent system suspend.
    if(!P->Online||P->Link.phase!=JcRead)return;
    UCHAR Tx[JcMaxTx],Sleep=0;unsigned Count=JcSubcommand(&P->Link,Tx,6,&Sleep,1);
    ULONGLONG End=NowMs()+100;BOOLEAN Sent=FALSE;
    do {
        if(!Sent)Sent=Transmit(P,Tx,Count);
        else if((ReadReg(P,Lsr)&0x60)==0x60)return;
        LARGE_INTEGER Delay;Delay.QuadPart=-10000;
        KeDelayExecutionThread(KernelMode,FALSE,&Delay);
    }while(NowMs()<End);
    P->LastError=STATUS_IO_TIMEOUT;
}
static NTSTATUS Stop(WDFDEVICE Device,WDF_POWER_DEVICE_STATE Target)
{
    JC_DEVICE *D=JcDevice(Device);KIRQL Irql;UNREFERENCED_PARAMETER(Target);
    KeAcquireSpinLock(&D->TimerLock,&Irql);D->Running=FALSE;KeReleaseSpinLock(&D->TimerLock,Irql);
    WdfTimerStop(D->Timer,TRUE);
    for(unsigned I=0;I<2;++I){
        UCHAR Off=0;(VOID)GpioIo(&D->Port[I],ChargePin,&Off);
        SleepRail(&D->Port[I]);Quiesce(&D->Port[I]);D->Port[I].Link.sample=false;
    }
    Submit(D);return STATUS_SUCCESS;
}
static NTSTATUS ExitD0(WDFDEVICE Device,WDF_POWER_DEVICE_STATE Target)
{UNREFERENCED_PARAMETER(Target);return RailPowerOff(JcDevice(Device));}
static NTSTATUS Release(WDFDEVICE Device,WDFCMRESLIST Translated)
{
    JC_DEVICE *D=JcDevice(Device);UNREFERENCED_PARAMETER(Translated);
    // PnP has disconnected both IRQs. Shutdown belongs in D0Exit; Release
    // must free every Prepare resource even after that shutdown failed.
    WdfTimerStop(D->Timer,TRUE);D->Running=FALSE;
    NTSTATUS S=D->Powered?STATUS_DEVICE_HARDWARE_ERROR:STATUS_SUCCESS;
    for(unsigned I=0;I<2;++I){
        D->Port[I].Online=FALSE;
        for(unsigned Pin=0;Pin<3;++Pin)ClosePin(&D->Port[I],Pin);
        if(!NT_SUCCESS(S))D->Port[I].LastError=S;
    }
    if(!NT_SUCCESS(S)){D->ReportedState=MAXULONG;Trace(D);}
    if(D->Vhf){VhfDelete(D->Vhf,TRUE);D->Vhf=NULL;}
    for(unsigned I=0;I<2;++I)if(D->Port[I].Uart){
        MmUnmapIoSpace((PVOID)D->Port[I].Uart,0x40);D->Port[I].Uart=NULL;
    }
    return S;
}
static NTSTATUS Prepare(WDFDEVICE Device,WDFCMRESLIST Raw,WDFCMRESLIST Translated)
{
    JC_DEVICE *D=JcDevice(Device);LARGE_INTEGER Uart[2]={{0},{0}},Id[6]={{0}};
    unsigned Memories=0,Irqs=0,Connections=0;
    if(D->Port[0].Uart||D->Port[1].Uart)return STATUS_DEVICE_BUSY;
    if(WdfCmResourceListGetCount(Raw)!=WdfCmResourceListGetCount(Translated))return STATUS_DEVICE_CONFIGURATION_ERROR;
    for(ULONG I=0;I<WdfCmResourceListGetCount(Translated);++I){
        PCM_PARTIAL_RESOURCE_DESCRIPTOR R=WdfCmResourceListGetDescriptor(Raw,I),T=WdfCmResourceListGetDescriptor(Translated,I);
        if(!R||!T)return STATUS_DEVICE_CONFIGURATION_ERROR;
        if(R->Type==CmResourceTypeMemory){
            unsigned Port=R->u.Memory.Start.QuadPart==0x70006200?0:1;
            if(T->Type!=CmResourceTypeMemory||R->u.Memory.Start.QuadPart!=(Port?0x70006040:0x70006200)||
               R->u.Memory.Length!=0x40||T->u.Memory.Length!=0x40||(Memories&(1u<<Port)))return STATUS_DEVICE_CONFIGURATION_ERROR;
            Uart[Port]=T->u.Memory.Start;Memories|=1u<<Port;
        }else if(T->Type==CmResourceTypeInterrupt){
            if(R->Type!=CmResourceTypeInterrupt||Irqs>=2||R->u.Interrupt.Vector!=(Irqs?69u:78u)||
               (T->Flags&CM_RESOURCE_INTERRUPT_LATCHED))return STATUS_DEVICE_CONFIGURATION_ERROR;
            ++Irqs;
        }else if(T->Type==CmResourceTypeConnection){
            if(Connections>=6||T->u.Connection.Class!=CM_RESOURCE_CONNECTION_CLASS_GPIO||
               T->u.Connection.Type!=CM_RESOURCE_CONNECTION_TYPE_GPIO_IO)return STATUS_DEVICE_CONFIGURATION_ERROR;
            Id[Connections].LowPart=T->u.Connection.IdLowPart;Id[Connections++].HighPart=(LONG)T->u.Connection.IdHighPart;
        }
    }
    if(Memories!=3||Irqs!=2||Connections!=6)return STATUS_DEVICE_CONFIGURATION_ERROR;
    for(unsigned I=0;I<6;++I){
        for(unsigned J=0;J<I;++J)if(Id[I].QuadPart==Id[J].QuadPart)return STATUS_DEVICE_CONFIGURATION_ERROR;}
    for(unsigned I=0;I<2;++I){
        JC_PORT *P=&D->Port[I];RtlCopyMemory(P->Connection,Id+I*3,sizeof(P->Connection));
        P->Uart=MmMapIoSpaceEx(Uart[I],0x40,PAGE_READWRITE|PAGE_NOCACHE);
        if(!P->Uart){(VOID)Release(Device,Translated);return STATUS_INSUFFICIENT_RESOURCES;}
    }
    return STATUS_SUCCESS;
}
static NTSTATUS Add(WDFDRIVER Driver,PWDFDEVICE_INIT Init)
{
    WDF_PNPPOWER_EVENT_CALLBACKS Pnp;WDF_OBJECT_ATTRIBUTES A;WDFDEVICE Device;
    UNREFERENCED_PARAMETER(Driver);
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&Pnp);
    Pnp.EvtDevicePrepareHardware=Prepare;Pnp.EvtDeviceReleaseHardware=Release;
    Pnp.EvtDeviceD0Entry=EnterD0;Pnp.EvtDeviceD0EntryPostInterruptsEnabled=Start;
    Pnp.EvtDeviceD0ExitPreInterruptsDisabled=Stop;Pnp.EvtDeviceD0Exit=ExitD0;
    WdfDeviceInitSetPnpPowerEventCallbacks(Init,&Pnp);
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&A,JC_DEVICE);
    NTSTATUS S=WdfDeviceCreate(&Init,&A,&Device);if(!NT_SUCCESS(S))return S;
    JC_DEVICE *D=JcDevice(Device);D->Device=Device;D->ReportedState=MAXULONG;
    KeInitializeSpinLock(&D->TimerLock);
    for(unsigned I=0;I<2;++I){
        JC_PORT *P=&D->Port[I];P->Device=D;P->Index=I;
        WDF_INTERRUPT_CONFIG Irq;WDF_INTERRUPT_CONFIG_INIT(&Irq,Receive,NULL);
        Irq.EvtInterruptEnable=Enable;Irq.EvtInterruptDisable=Disable;
        WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&A,JC_INTERRUPT);
        S=WdfInterruptCreate(Device,&Irq,&A,&P->Interrupt);if(!NT_SUCCESS(S))return S;
        JcInterrupt(P->Interrupt)->Port=P;
    }
    WDF_TIMER_CONFIG Timer;WDF_TIMER_CONFIG_INIT(&Timer,Poll);Timer.AutomaticSerialization=FALSE;
    WDF_OBJECT_ATTRIBUTES_INIT(&A);A.ParentObject=Device;A.ExecutionLevel=WdfExecutionLevelPassive;
    return WdfTimerCreate(&Timer,&A,&D->Timer);
}
NTSTATUS DriverEntry(PDRIVER_OBJECT Object,PUNICODE_STRING Path)
{
    WDF_DRIVER_CONFIG C;WDF_DRIVER_CONFIG_INIT(&C,Add);
    return WdfDriverCreate(Object,Path,WDF_NO_OBJECT_ATTRIBUTES,&C,WDF_NO_HANDLE);
}
