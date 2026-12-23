/* SPDX-License-Identifier: GPL-2.0-only */
/* Icosa GPU bridge on the existing SwitchFan endpoint. The two ACPI SPB
 * connections use the existing I2C5 controller, not a second MMIO owner. */
#define BRIDGE_IOCTL 0x00222410u
#define BRIDGE_QUERY_ADDRESS 0x100u
#define BRIDGE_REPORT_GPU_STATUS 0x107u
typedef struct { ULONG address, reg, write, value; } BRIDGE_REQUEST;
static PSWFAN_DEVICE g_EristaDevice;

static WDFIOTARGET EristaTarget(UCHAR address)
{
    if (!g_EristaDevice) return NULL;
    return address == 0x1c ? g_EristaDevice->GpuPmic :
        address == 0x3c ? g_EristaDevice->SystemPmic : NULL;
}

static BOOLEAN PmicReadRetry(UCHAR address, UCHAR reg, UCHAR *value)
{
    WDFIOTARGET target = EristaTarget(address);
    if (!target) return FALSE;
    for (ULONG i = 0; i < 3; ++i)
        if (NT_SUCCESS(SwFanReadReg(target, reg, value))) return TRUE;
    return FALSE;
}

static BOOLEAN PmicWriteRetry(UCHAR address, UCHAR reg, UCHAR value)
{
    WDFIOTARGET target = EristaTarget(address);
    UCHAR bytes[] = { reg, value };
    WDF_MEMORY_DESCRIPTOR input;
    WDF_REQUEST_SEND_OPTIONS options;
    ULONG_PTR written;
    if (!target) return FALSE;
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&input, bytes, sizeof(bytes));
    WDF_REQUEST_SEND_OPTIONS_INIT(&options, WDF_REQUEST_SEND_OPTION_TIMEOUT);
    options.Timeout = WDF_REL_TIMEOUT_IN_MS(500);
    for (ULONG i = 0; i < 3; ++i) {
        written = 0;
        if (NT_SUCCESS(WdfIoTargetSendWriteSynchronously(target, NULL, &input, NULL,
                &options, &written)) && written == sizeof(bytes)) return TRUE;
    }
    return FALSE;
}

#include "erista_gpu.h"
#include "../../../../../Common/SwitchFan/dp_rail.h"

static NTSTATUS EristaRequest(PSWFAN_DEVICE dev, BRIDGE_REQUEST *r)
{
    ULONG hidrev, odm4;
    UCHAR temp;
    if (dev->Stopping || !dev->GpuPmic || !dev->SystemPmic) return STATUS_DEVICE_NOT_READY;
    g_EristaDevice = dev;
    if (!BridgeReadWord(0x70000804ULL, &hidrev) ||
        !BridgeReadWord(0x7000f9d8ULL, &odm4)) return STATUS_DEVICE_NOT_READY;
    if ((hidrev & 0xfff0u) != 0x2110u || (odm4 & 0xf0104u) != 4u)
        return STATUS_NOT_SUPPORTED;
    if(r->reg>=DP_RAIL_QUERY&&r->reg<=DP_SHARED_LEVEL2)
        return SwDpRailRequest(dev->SystemPmic,0,r);
    if (r->reg == BRIDGE_QUERY_ADDRESS || r->reg == RAIL_CLAIM || r->reg == RAIL_RELEASE ||
        (r->reg == BRIDGE_REPORT_GPU_STATUS && (r->address & RAIL_HANDOFF_MASK) == RAIL_HANDOFF_MAGIC))
        return SwGpuRailRequest(r, ERISTA_GPU_PMIC);
    if (r->address == ERISTA_GPU_PMIC) return EristaRawRequest(r);
    if (r->address || r->write > 1) return STATUS_INVALID_PARAMETER;
    switch (r->reg) {
    case 0x101: /* PLLP readback. */
        if (r->write) return STATUS_INVALID_PARAMETER;
        return BridgeReadWord(0x600060a0ULL, &r->value) ? STATUS_SUCCESS : STATUS_IO_DEVICE_ERROR;
    case 0x102: /* Real TMP451 remote reading; never invent a temperature. */
        if (r->write) return STATUS_INVALID_PARAMETER;
        if (!NT_SUCCESS(SwFanReadReg(dev->Sensor, TMP451_REMOTE, &temp)))
            return STATUS_IO_DEVICE_ERROR;
        r->value = temp;
        return STATUS_SUCCESS;
    case 0x104: /* Fixed-frequency policy. No claim about EMC rate or ownership. */
        if (r->write) return STATUS_INVALID_PARAMETER;
        r->value = 0;
        return STATUS_SUCCESS;
    case 0x105: case 0x106: case 0x107: case 0x108:
        if (!r->write) return STATUS_INVALID_PARAMETER;
        SwFanTrace(r->reg == 0x105 ? L"GpuKHz" : r->reg == 0x106 ? L"GpuUV" :
            r->reg == 0x107 ? L"GpuStatus" : L"GpuAbi", r->value);
        return STATUS_SUCCESS;
    default:
        return STATUS_NOT_SUPPORTED;
    }
}

static NTSTATUS SwFanGpuRequest(PSWFAN_DEVICE dev, WDFREQUEST request, ULONG_PTR *info)
{
    BRIDGE_REQUEST *input, *output, operation;
    NTSTATUS status;
    if (WdfRequestGetRequestorMode(request) != KernelMode) return STATUS_ACCESS_DENIED;
    status = WdfRequestRetrieveInputBuffer(request, sizeof(*input), (PVOID *)&input, NULL);
    if (!NT_SUCCESS(status)) return status;
    status = WdfRequestRetrieveOutputBuffer(request, sizeof(*output), (PVOID *)&output, NULL);
    if (!NT_SUCCESS(status)) return status;
    operation = *input;
    status = EristaRequest(dev, &operation);
    if (NT_SUCCESS(status)) { *output = operation; *info = sizeof(*output); }
    return status;
}

static NTSTATUS SwFanGpuQueryStop(WDFDEVICE device)
{
    PSWFAN_DEVICE dev = SwFanGetDevice(device);
    NTSTATUS status;
    WdfWaitLockAcquire(dev->BacklightLock, NULL);
    status = (g_gpuRail.owned || g_dpRail.owned) ? STATUS_DEVICE_BUSY : STATUS_SUCCESS;
    WdfWaitLockRelease(dev->BacklightLock);
    return status;
}
