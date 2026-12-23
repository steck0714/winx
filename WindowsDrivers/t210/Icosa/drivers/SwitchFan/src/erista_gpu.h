/* SPDX-License-Identifier: GPL-2.0-only */
/* Icosa DT + max8973-regulator.c, Switchroot kernel 2d0059fd3167.
 * Caller serializes requests with the SwitchFan lock; SPB owns I2C5. Snapshot before writes;
 * retain the snapshot through partial restore and repeated release. */
#define ERISTA_GPU_PMIC 0x1cu
#define ERISTA_SYSTEM_PMIC 0x3cu
#define ERISTA_GPIO6 0x3cu
#define ERISTA_GPIO_ALT 0x40u
#define ERISTA_ENABLE 0x80u
#include "../../../../../Common/SwitchFan/rail.h"

static BOOLEAN EristaWrite(UCHAR address, UCHAR reg, UCHAR value)
{
    UCHAR check;
    return PmicWriteRetry(address, reg, value) &&
           PmicReadRetry(address, reg, &check) && check == value;
}

static VOID EristaDisableDelay(VOID)
{
    LARGE_INTEGER delay;
    delay.QuadPart = -600000; /* Icosa regulator-disable-ramp-delay, 60000 us. */
    KeDelayExecutionThread(KernelMode, FALSE, &delay);
}

static NTSTATUS SwGpuSnapshot(VOID)
{
    for (ULONG i = 0; i < 4; ++i)
        if (!PmicReadRetry(ERISTA_GPU_PMIC, (UCHAR)i, &g_gpuRail.saved[i]))
            return STATUS_IO_DEVICE_ERROR;
    if (!PmicReadRetry(ERISTA_SYSTEM_PMIC, ERISTA_GPIO6, &g_gpuRail.saved[4]) ||
        !PmicReadRetry(ERISTA_SYSTEM_PMIC, ERISTA_GPIO_ALT, &g_gpuRail.saved[5]))
        return STATUS_IO_DEVICE_ERROR;
    return STATUS_SUCCESS;
}

static NTSTATUS EristaPrepare(VOID)
{
    UCHAR alternate, enable;
    if (!g_gpuRail.owned || !SwGpuIsolated()) return STATUS_INVALID_DEVICE_STATE;
    if (g_gpuRail.prepared) return STATUS_SUCCESS;
    g_gpuRail.changed = TRUE;
    if (!PmicReadRetry(ERISTA_GPU_PMIC, 0, &enable) ||
        !EristaWrite(ERISTA_GPU_PMIC, 0, enable & ~ERISTA_ENABLE))
        return STATUS_IO_DEVICE_ERROR;
    EristaDisableDelay();
    /* DT: 12 mV/us, remote sense, falling slew, active discharge, 120 C.
     * max8973_parse_dt defaults ETR off and nominal inductance. */
    if (!EristaWrite(ERISTA_GPU_PMIC, 2, 0x90) ||
        !EristaWrite(ERISTA_GPU_PMIC, 3, 0xad) ||
        !PmicReadRetry(ERISTA_SYSTEM_PMIC, ERISTA_GPIO_ALT, &alternate) ||
        !EristaWrite(ERISTA_SYSTEM_PMIC, ERISTA_GPIO_ALT, alternate & ~0x40u) ||
        !EristaWrite(ERISTA_SYSTEM_PMIC, ERISTA_GPIO6, 0x09))
        return STATUS_IO_DEVICE_ERROR;
    g_gpuRail.prepared = TRUE;
    return STATUS_SUCCESS;
}

static NTSTATUS SwGpuRestore(VOID)
{
    UCHAR enable, alternate;
    if (!g_gpuRail.owned) return STATUS_SUCCESS;
    if (!SwGpuIsolated()) return STATUS_DEVICE_BUSY;
    if (g_gpuRail.changed) {
        if (!PmicReadRetry(ERISTA_GPU_PMIC, 0, &enable) ||
            !EristaWrite(ERISTA_GPU_PMIC, 0, enable & ~ERISTA_ENABLE))
            return STATUS_IO_DEVICE_ERROR;
        EristaDisableDelay();
        if (!EristaWrite(ERISTA_GPU_PMIC, 2, g_gpuRail.saved[2]) ||
            !EristaWrite(ERISTA_GPU_PMIC, 3, g_gpuRail.saved[3]) ||
            !EristaWrite(ERISTA_GPU_PMIC, 1, g_gpuRail.saved[1]) ||
            !EristaWrite(ERISTA_SYSTEM_PMIC, ERISTA_GPIO6, g_gpuRail.saved[4]) ||
            !PmicReadRetry(ERISTA_SYSTEM_PMIC, ERISTA_GPIO_ALT, &alternate) ||
            !EristaWrite(ERISTA_SYSTEM_PMIC, ERISTA_GPIO_ALT,
                (alternate & ~0x40u) | (g_gpuRail.saved[5] & 0x40u)) ||
            !EristaWrite(ERISTA_GPU_PMIC, 0, g_gpuRail.saved[0]))
            return STATUS_IO_DEVICE_ERROR;
    }
    return STATUS_SUCCESS;
}

static NTSTATUS EristaRawRequest(BRIDGE_REQUEST *r)
{
    UCHAR value, selected;
    NTSTATUS status;
    if (r->address != ERISTA_GPU_PMIC || r->reg > 5 || r->write > 1 || r->value > 255)
        return STATUS_INVALID_PARAMETER;
    if (!r->write) {
        if (!PmicReadRetry(ERISTA_GPU_PMIC, (UCHAR)r->reg, &value))
            return STATUS_IO_DEVICE_ERROR;
        r->value = value;
        return STATUS_SUCCESS;
    }
    if (!g_gpuRail.owned || r->reg > 1) return STATUS_ACCESS_DENIED;
    /* Icosa's DT constrains active VOUT to 618750..1150000 uV. */
    if ((r->value & 0x7fu) < 2 || (r->value & 0x7fu) > 87)
        return STATUS_ACCESS_DENIED;
    if (r->reg == 0 && (r->value & ERISTA_ENABLE)) {
        if (!PmicReadRetry(ERISTA_GPU_PMIC, 1, &selected)) return STATUS_IO_DEVICE_ERROR;
        if ((selected & 0x7fu) < 2 || (selected & 0x7fu) > 87) return STATUS_ACCESS_DENIED;
    }
    status = EristaPrepare();
    if (!NT_SUCCESS(status)) return status;
    return EristaWrite(ERISTA_GPU_PMIC, (UCHAR)r->reg, (UCHAR)r->value) ?
        STATUS_SUCCESS : STATUS_IO_DEVICE_ERROR;
}
