/* SPDX-License-Identifier: GPL-2.0-or-later
 * Single BM92 command owner, using the battery's SPB connection and lock.
 * B01 ISR and the complete read/status/command step share the passive IRQ
 * lock. An old read-to-clear completion cannot acknowledge a new command.
 */
static int32_t SwBatDockRead(void *Context,uint8_t Reg,uint8_t *Data,uint32_t Length)
{
    PSWBAT_DEVICE Dev=Context;
    NTSTATUS s=SwBatReadRegs(Dev->Pd,Reg,Data,Length);
    return NT_SUCCESS(s)?0:s;
}
static int32_t SwBatDockWrite(void *Context,uint8_t Reg,const uint8_t *Data,uint32_t Length)
{
    PSWBAT_DEVICE Dev=Context;
    NTSTATUS s=SwBatWriteRegs(Dev->Pd,Reg,Data,Length);
    return NT_SUCCESS(s)?0:s;
}
static NTSTATUS SwBatDockStatus(int32_t Value)
{
    switch(Value) {
    case 0:return STATUS_SUCCESS;
    case SwDockUnsupported:return STATUS_NOT_SUPPORTED;
    case SwDockProtocol:return STATUS_DEVICE_PROTOCOL_ERROR;
    case SwDockTimeout:return STATUS_IO_TIMEOUT;
    case SwDockBusy:return STATUS_DEVICE_BUSY;
    default:return (NTSTATUS)Value;
    }
}
static NTSTATUS SwBatDockStep(PSWBAT_DEVICE Dev,BOOLEAN Stop)
{
    SWDOCK_IO Io={Dev,SwBatDockRead,SwBatDockWrite};
    USHORT Alert=0,S1=0;int32_t Result=0;
    if(!SwDockBoardLanes(Dev->PdBoard)||Dev->Connections<3||!Dev->Pd) return STATUS_SUCCESS;
#ifdef SWITCH_B01_BATTERY
    if(Dev->PdInterrupt)WdfInterruptAcquireLock(Dev->PdInterrupt);
#endif
    NTSTATUS Status=SwBatRead16(Dev->Pd,2,&Alert);
#ifdef SWITCH_B01_BATTERY
    /* If the new read failed, retain the IRQ's already-observed events. */
    if(NT_SUCCESS(Status))Alert|=(USHORT)InterlockedExchange(&Dev->PdAlerts,0);
#endif
    if(NT_SUCCESS(Status)) {
        Dev->DockAlerts|=Alert;
        Status=SwBatRead16(Dev->Pd,BM_STATUS1,&S1);
    }
    if(NT_SUCCESS(Status)) {
        ULONGLONG Now=KeQueryInterruptTime()/10000u;
        if(!(S1&BM_INSERT))Dev->DockFault=FALSE;
        if(!Stop&&!Dev->DockFault&&Dev->Dock.phase==SwDockIdle&&!(S1&BM_SRC_MODE)&&
           (S1&BM_INSERT)&&!(S1&BM_CMD_BUSY)) {
            /* Keep input at <=500 mA during a contract transition. Never
             * clear HIZ or raise a smaller inherited/current input limit. */
            UCHAR Input;
            Status=SwBatReadRegs(Dev->Charger,BQ_INPUT_SRC,&Input,1);
            if(NT_SUCCESS(Status)&&(Input&BQ_IINLIM_MASK)>2)
                Status=SwBatWrite8(Dev->Charger,BQ_INPUT_SRC,(UCHAR)((Input&~BQ_IINLIM_MASK)|2));
        }
        if(NT_SUCCESS(Status)) {
            unsigned Before=Dev->Dock.phase;
            Alert=Dev->DockAlerts;Dev->DockAlerts=0;
            Result=SwDockTick(&Dev->Dock,&Io,Dev->PdBoard,Alert,S1,Now,Stop||Dev->DockFault);
            Status=SwBatDockStatus(Result);
            if(!Stop&&!Dev->DockFault&&Before==SwDockPowerReady &&
               (Dev->Dock.phase==SwDockSwap||Dev->Dock.phase==SwDockVdm))
                Dev->DockCurrentDue=Now+2000; /* bm92txx power_work delay */
        }
        if(!NT_SUCCESS(Status)&&Status!=STATUS_DEVICE_BUSY)Dev->DockFault=TRUE;
        Dev->DockTime=KeQueryInterruptTime();
        Dev->DockConnected=(S1&BM_INSERT)!=0;
    }
#ifdef SWITCH_B01_BATTERY
    if(Dev->PdInterrupt)WdfInterruptReleaseLock(Dev->PdInterrupt);
#endif
    Dev->DockStatus=Status;
    if(!NT_SUCCESS(Status))Dev->DockLastError=Status;
    return Status;
}
static VOID SwBatDockPoll(PSWBAT_DEVICE Dev)
{
    if(!SwDockBoardLanes(Dev->PdBoard)||!Dev->PdConfigured||Dev->Connections<3)return;
    if(Dev->Usbc==UsbcIdle&&!Dev->Dock.owned)return; /* USB's role debounce */
    unsigned Before=Dev->Dock.phase;
    NTSTATUS Status=SwBatDockStep(Dev,FALSE);
    if(NT_SUCCESS(Status)&&Dev->DockCurrentDue&&KeQueryInterruptTime()/10000u>=Dev->DockCurrentDue) {
        Dev->DockCurrentDue=0;
        if(Dev->Usbc==UsbcSink) {
            NTSTATUS Current=SwBatConfigureSink(Dev);
            SwBatTrace(L"DockInputPolicyStatus",(ULONG)Current);
        }
    }
    if(Dev->Dock.phase!=Before) {
        SwBatTrace(L"DockPhase",Dev->Dock.phase);
        SwBatTrace(L"DockProtocolStatus",(ULONG)Status);
        SwBatTrace(L"DockLanes",Dev->Dock.lanes);
    }
}
/* The self-managed timer has drained and SPB is still in D0. Do not close
 * targets or cut PX3/PK5 while command/DP ownership remains unresolved. */
static NTSTATUS SwBatDockStop(PSWBAT_DEVICE Dev)
{
    if(!SwDockBoardLanes(Dev->PdBoard)||!Dev->Dock.owned)return STATUS_SUCCESS;
    ULONGLONG End=KeQueryInterruptTime()+20000000u; /* 2 s per stop attempt */
    /* A fresh stop attempt reconciles a previously failed/timed-out command
     * using live BUSY/DP state, never a blind full PD reset. */
    Dev->Dock.stopping=FALSE;
    while(Dev->Dock.owned) {
        NTSTATUS Status=SwBatDockStep(Dev,TRUE);
        if(!NT_SUCCESS(Status))return Status;
        if(!Dev->Dock.owned)break;
        if(KeQueryInterruptTime()>=End)return STATUS_IO_TIMEOUT;
        SwBatSleepMs(20);
    }
    Dev->DockCurrentDue=Dev->DockTime=0;Dev->DockFault=FALSE;
    return STATUS_SUCCESS;
}
static VOID SwBatDockSnapshot(PSWBAT_DEVICE Dev,SWBAT_DOCK_STATUS *Out)
{
    RtlZeroMemory(Out,sizeof(*Out));Out->Version=SWBAT_DOCK_VERSION;
    Out->Board=Dev->PdBoard;Out->Epoch=Dev->Dock.epoch;Out->Phase=Dev->Dock.phase;
    Out->Lanes=Dev->Dock.lanes;Out->CableSide=Dev->Dock.side;Out->DpStatus=Dev->Dock.dp_status;
    Out->LastStatus=(ULONG)Dev->DockLastError;Out->ProtocolError=(ULONG)Dev->Dock.error;
    ULONGLONG Age=Dev->DockTime?(KeQueryInterruptTime()-Dev->DockTime)/10000u:MAXULONG;
    Out->SampleAgeMs=Age>MAXULONG?MAXULONG:(ULONG)Age;
    if(!Dev->Stopping&&Dev->DockConnected&&NT_SUCCESS(Dev->DockStatus)&&Age<=2000)Out->Flags|=SWBAT_DOCK_VALID;
    if(Dev->Dock.configured&&(Out->Flags&SWBAT_DOCK_VALID))Out->Flags|=SWBAT_DOCK_CONFIGURED;
    if(Dev->Dock.hub_ready&&(Out->Flags&SWBAT_DOCK_CONFIGURED))Out->Flags|=SWBAT_DOCK_HUB_READY;
    if(Dev->Dock.nintendo)Out->Flags|=SWBAT_DOCK_NINTENDO;
    if(Dev->Dock.owned)Out->Flags|=SWBAT_DOCK_OWNER_RETAINED;
}
