/* SPDX-License-Identifier: GPL-2.0-only */
/* Iowa/Aula GPU capability of SwitchFan. CPU, EMC and LCD backlight are not
 * prerequisites. Uses the existing SPB targets and the common rail protocol. */
#include "../../../TegraGpu/windows/pmic.h"
#define BRIDGE_QUERY_ADDRESS 0x100u
#define BRIDGE_REPORT_GPU_STATUS 0x107u
typedef struct tg_gpu_pmic_request BRIDGE_REQUEST;
#include "../../../../../../Common/SwitchFan/rail.h"
#include "../../../../../../Common/SwitchFan/dp_rail.h"

static PSWFAN_DEVICE g_B01Device;

static NTSTATUS SwB01Write(UCHAR reg, UCHAR value)
{
    UCHAR bytes[2] = {reg,value}, check;
    WDF_MEMORY_DESCRIPTOR memory;
    WDF_REQUEST_SEND_OPTIONS options;
    ULONG_PTR written=0;
    NTSTATUS status;
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&memory,bytes,sizeof(bytes));
    WDF_REQUEST_SEND_OPTIONS_INIT(&options,WDF_REQUEST_SEND_OPTION_TIMEOUT);
    options.Timeout=WDF_REL_TIMEOUT_IN_MS(200);
    status=WdfIoTargetSendWriteSynchronously(g_B01Device->Pmic,NULL,&memory,NULL,&options,&written);
    if(!NT_SUCCESS(status))return status;
    if(written!=sizeof(bytes))return STATUS_DEVICE_PROTOCOL_ERROR;
    status=SwFanReadReg(g_B01Device->Pmic,reg,&check);
    if(!NT_SUCCESS(status))return status;
    return check==value?STATUS_SUCCESS:STATUS_DEVICE_DATA_ERROR;
}

static NTSTATUS SwGpuSnapshot(VOID)
{
    NTSTATUS status=SwFanReadReg(g_B01Device->Pmic,6,&g_gpuRail.saved[0]);
    if(NT_SUCCESS(status))status=SwFanReadReg(g_B01Device->Pmic,0x23,&g_gpuRail.saved[1]);
    return status;
}

static NTSTATUS SwB01Enable(UCHAR enabled)
{
    UCHAR current;
    NTSTATUS status=SwFanReadReg(g_B01Device->Pmic,6,&current);
    if(!NT_SUCCESS(status))return status;
    return SwB01Write(6,(UCHAR)((current&~1u)|(enabled&1u)));
}

static NTSTATUS SwGpuRestore(VOID)
{
    NTSTATUS status;
    if(!g_gpuRail.changed)return STATUS_SUCCESS;
    /* An inherited active M1 may also be the boot memory floor. Never pulse
     * it off during release. A disabled snapshot may contain a low raw VOUT. */
    status=(g_gpuRail.saved[0]&1u)?STATUS_SUCCESS:SwB01Enable(0);
    if(NT_SUCCESS(status))status=SwB01Write(0x23,g_gpuRail.saved[1]);
    if(NT_SUCCESS(status))status=SwB01Enable(g_gpuRail.saved[0]);
    return status;
}

static NTSTATUS SwB01Identify(PSWFAN_DEVICE dev)
{
    ULONG hidrev,odm4,phase;
    if(!BridgeReadWord(0x70000804ULL,&hidrev) ||
       !BridgeReadWord(0x7000f9d8ULL,&odm4) || !BridgeReadWord(0x7000fa40ULL,&phase))
        return STATUS_DEVICE_NOT_READY;
    if((hidrev&0xfff0u)!=0x2120u ||
       ((odm4&0xf0104u)!=0x10000u && (odm4&0xf0104u)!=0x40000u))
        return STATUS_NOT_SUPPORTED;
    dev->Config.PmicAddress=(phase&1u)?0x33u:0x31u;
    dev->DpBoard=(odm4&0xf0104u)==0x10000u?2:3;
    g_B01Device=dev;
    return STATUS_SUCCESS;
}

static NTSTATUS SwB01Temperature(PSWFAN_DEVICE dev,ULONG *value)
{
    UCHAR remote,local;
    NTSTATUS status=SwFanReadReg(dev->Sensor,TMP451_REMOTE,&remote);
    if(NT_SUCCESS(status))status=SwFanReadReg(dev->Sensor,TMP451_LOCAL,&local);
    if(!NT_SUCCESS(status))return status;
    *value=remote>local?remote:local;
    return STATUS_SUCCESS;
}

static NTSTATUS SwB01GpuOperation(PSWFAN_DEVICE dev,BRIDGE_REQUEST *op)
{
    UCHAR current;
    ULONG temperature;
    NTSTATUS status;
    if(dev->Stopping || !dev->Pmic || !dev->Sensor)return STATUS_DEVICE_NOT_READY;
    g_B01Device=dev;
    if(op->reg>=DP_RAIL_QUERY&&op->reg<=DP_SHARED_LEVEL2)
        return SwDpRailRequest(dev->SystemPmic,dev->DpBoard,op);
    if(op->reg==BRIDGE_QUERY_ADDRESS || op->reg==RAIL_CLAIM || op->reg==RAIL_RELEASE ||
       (op->reg==BRIDGE_REPORT_GPU_STATUS && (op->address&RAIL_HANDOFF_MASK)==RAIL_HANDOFF_MAGIC))
        return SwGpuRailRequest(op,(UCHAR)dev->Config.PmicAddress);
    if(!op->address) {
        if(!op->write && (op->reg==0x101 || op->reg==0x102)) {
            ULONG value=0;
            status=op->reg==0x101?(BridgeReadWord(0x600060a0ULL,&value)?STATUS_SUCCESS:STATUS_IO_DEVICE_ERROR):
                SwB01Temperature(dev,&value);
            if(NT_SUCCESS(status))op->value=value;
            return status;
        }
        if(!op->write && op->reg==0x104){op->value=0;return STATUS_SUCCESS;}
        if(op->write==1 && op->reg>=0x105 && op->reg<=0x108)return STATUS_SUCCESS;
        return STATUS_NOT_SUPPORTED; /* No guessed EMC rate/vote. */
    }
    if(op->address!=dev->Config.PmicAddress || op->write>1 || op->value>255 ||
       (op->reg!=6 && op->reg!=0x23))return STATUS_INVALID_PARAMETER;
    if(!op->write) {
        status=SwFanReadReg(dev->Pmic,(UCHAR)op->reg,&current);
        if(NT_SUCCESS(status))op->value=current;
        return status;
    }
    if(!g_gpuRail.owned)return STATUS_ACCESS_DENIED;
    if(op->reg==0x23) {
        /* Existing board bridge range. Preserve a higher inherited active M1
         * floor; this GPU-only profile does not retune the memory controller. */
        if(op->value<70 || op->value>160 ||
           ((g_gpuRail.saved[0]&1u) && op->value<g_gpuRail.saved[1]))return STATUS_ACCESS_DENIED;
        g_gpuRail.changed=TRUE;
        return SwB01Write(0x23,(UCHAR)op->value);
    }
    if(op->value&1u) {
        status=SwB01Temperature(dev,&temperature);
        if(!NT_SUCCESS(status))return status;
        if(temperature>=80)return STATUS_DEVICE_NOT_READY;
        status=SwFanReadReg(dev->Pmic,0x23,&current);
        if(!NT_SUCCESS(status))return status;
        if(current<70 || current>160)return STATUS_ACCESS_DENIED;
    }
    g_gpuRail.changed=TRUE;
    return SwB01Enable((UCHAR)op->value);
}

static NTSTATUS SwFanGpuPmic(PSWFAN_DEVICE dev,WDFREQUEST request,ULONG_PTR *info)
{
    BRIDGE_REQUEST *input,*output,op;
    NTSTATUS status;
    if(WdfRequestGetRequestorMode(request)!=KernelMode)return STATUS_ACCESS_DENIED;
    status=WdfRequestRetrieveInputBuffer(request,sizeof(op),(PVOID *)&input,NULL);
    if(!NT_SUCCESS(status))return status;
    status=WdfRequestRetrieveOutputBuffer(request,sizeof(op),(PVOID *)&output,NULL);
    if(!NT_SUCCESS(status))return status;
    op=*input;
    WdfWaitLockAcquire(dev->BacklightLock,NULL);
    status=SwB01GpuOperation(dev,&op);
    WdfWaitLockRelease(dev->BacklightLock);
    if(NT_SUCCESS(status)){*output=op;*info=sizeof(op);}
    return status;
}

static NTSTATUS SwB01QueryStop(WDFDEVICE device)
{
    PSWFAN_DEVICE dev=SwFanGetDevice(device);
    NTSTATUS status;
    WdfWaitLockAcquire(dev->BacklightLock,NULL);
    status=(g_gpuRail.owned||g_dpRail.owned)?STATUS_DEVICE_BUSY:STATUS_SUCCESS;
    WdfWaitLockRelease(dev->BacklightLock);
    return status;
}

static NTSTATUS SwB01Release(WDFDEVICE device)
{
    PSWFAN_DEVICE dev=SwFanGetDevice(device);
    NTSTATUS status;
    WdfWaitLockAcquire(dev->BacklightLock,NULL);
    g_B01Device=dev;
    status=SwDpReleaseOwned();
    if(NT_SUCCESS(status))status=SwGpuReleaseOwned();
    if(NT_SUCCESS(status))dev->Stopping=TRUE; /* Close admission atomically with release. */
    WdfWaitLockRelease(dev->BacklightLock);
    return status;
}
