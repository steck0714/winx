/* SPDX-License-Identifier: GPL-2.0-only */
/* Shared SwitchFan GPU ownership wire protocol. One named endpoint exists per
 * machine. Caller holds its passive lock. Backends implement snapshot/restore;
 * claim is non-mutating and failed restore retains ownership for retry. */
#define RAIL_ABI 0x00010001u
#define RAIL_QUERY_MAGIC 0x5241494cu
#define RAIL_ACK 0x80000000u
#define RAIL_CLAIMED 1u
#define RAIL_HANDOFF 2u
#define RAIL_ISOLATED 4u
#define RAIL_RELEASE 0x10du
#define RAIL_CLAIM 0x10eu
#define RAIL_HANDOFF_MASK 0xffffff00u
#define RAIL_HANDOFF_MAGIC 0x52484f00u

static struct {
    BOOLEAN owned, changed, prepared, handoff;
    ULONG token, sequence;
    UCHAR saved[6]; /* Backend-owned raw snapshot: 6 Icosa bytes or 2 B01 bytes. */
} g_gpuRail;

static BOOLEAN BridgeReadWord(ULONGLONG physical, ULONG *value)
{
    PHYSICAL_ADDRESS address;
    volatile ULONG *reg;
    address.QuadPart = physical;
    reg = MmMapIoSpace(address, sizeof(*reg), MmNonCached);
    if (!reg) return FALSE;
    *value = *reg;
    MmUnmapIoSpace((PVOID)reg, sizeof(*reg));
    return *value != MAXULONG;
}

static BOOLEAN SwGpuIsolated(VOID)
{
    ULONG reset, clamp;
    return BridgeReadWord(0x6000628cULL, &reset) &&
           BridgeReadWord(0x7000e6d4ULL, &clamp) &&
           (reset & 0x01000000u) && (clamp & 1u);
}

static NTSTATUS SwGpuSnapshot(VOID);
static NTSTATUS SwGpuRestore(VOID);

static NTSTATUS SwGpuReleaseOwned(VOID)
{
    NTSTATUS status;
    if (!g_gpuRail.owned) return STATUS_SUCCESS;
    if (!SwGpuIsolated()) return STATUS_DEVICE_BUSY;
    status = SwGpuRestore();
    if (NT_SUCCESS(status))
        g_gpuRail.owned = g_gpuRail.changed = g_gpuRail.prepared = g_gpuRail.handoff = FALSE;
    return status;
}

static NTSTATUS SwGpuRailRequest(BRIDGE_REQUEST *r, UCHAR address)
{
    if (r->reg == BRIDGE_QUERY_ADDRESS && !r->write &&
        (r->address == 0 || r->address == RAIL_QUERY_MAGIC)) {
        r->value = address;
        if (r->address == RAIL_QUERY_MAGIC) {
            r->address = RAIL_ACK | (g_gpuRail.owned ? RAIL_CLAIMED : 0) |
                (g_gpuRail.handoff ? RAIL_HANDOFF : 0) |
                (SwGpuIsolated() ? RAIL_ISOLATED : 0);
            r->write = (g_gpuRail.sequence << 16) | g_gpuRail.token;
        }
        return STATUS_SUCCESS;
    }
    if (r->reg == RAIL_CLAIM && r->write == 1 && r->value == RAIL_ABI &&
        r->address && r->address <= 0xffffu) {
        NTSTATUS status;
        if (g_gpuRail.owned || !SwGpuIsolated()) return STATUS_DEVICE_BUSY;
        status = SwGpuSnapshot();
        if (!NT_SUCCESS(status)) return status;
        g_gpuRail.sequence = (g_gpuRail.sequence + 1) & 0xffffu;
        if (!g_gpuRail.sequence) g_gpuRail.sequence = 1;
        if (g_gpuRail.sequence < r->address) g_gpuRail.sequence = r->address;
        g_gpuRail.token = g_gpuRail.sequence;
        g_gpuRail.owned = TRUE;
        g_gpuRail.changed = g_gpuRail.prepared = g_gpuRail.handoff = FALSE;
        r->address = RAIL_ACK | g_gpuRail.token;
        return STATUS_SUCCESS;
    }
    if (r->reg == RAIL_RELEASE && r->write == 1 && r->address == address) {
        if ((r->value >> 16) != g_gpuRail.token) return STATUS_INVALID_DEVICE_STATE;
        return SwGpuReleaseOwned();
    }
    if (r->reg == BRIDGE_REPORT_GPU_STATUS && r->write == 1 &&
        (r->address & RAIL_HANDOFF_MASK) == RAIL_HANDOFF_MAGIC &&
        (r->address & 0xffu) == address) {
        if ((r->value >> 16) != g_gpuRail.token) return STATUS_INVALID_DEVICE_STATE;
        g_gpuRail.handoff = g_gpuRail.owned && (r->value & RAIL_HANDOFF);
        return STATUS_SUCCESS;
    }
    return STATUS_INVALID_PARAMETER;
}

