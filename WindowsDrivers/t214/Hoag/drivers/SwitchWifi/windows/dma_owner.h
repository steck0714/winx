/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef SWIFI_DMA_OWNER_H
#define SWIFI_DMA_OWNER_H

#include <ntddk.h>
#include <wdf.h>

typedef struct SWIFI_DMA_OWNER SWIFI_DMA_OWNER;

typedef struct SWIFI_DMA_BUFFER {
    SWIFI_DMA_OWNER *Owner;
    LIST_ENTRY Link;
    PVOID Memory;
    PHYSICAL_ADDRESS Logical;
    ULONG Length;
} SWIFI_DMA_BUFFER;

/* One physical BCM4356. A live owner survives WDF device-context disposal.
 * Its HAL buffers and driver-image pin are released only after the existing
 * stop/reset paths have retired every published address. An unresolved owner
 * rejects a second preparation rather than growing a new pool after removal.
 * These APIs are cold lifecycle/flow operations, never packet completions. */
_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS SwifiDmaCreate(WDFDEVICE Device, ULONG MaximumLength, SWIFI_DMA_OWNER **Owner);

_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS SwifiDmaAllocate(SWIFI_DMA_OWNER *Owner, SIZE_T Length, SWIFI_DMA_BUFFER **Buffer);

/* Caller proves this buffer was never published, completed, or was reset. */
_IRQL_requires_(PASSIVE_LEVEL)
VOID SwifiDmaFreeAfterStop(SWIFI_DMA_BUFFER *Buffer);

/* All callers must be drained and all buffers explicitly retired first. */
_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS SwifiDmaDeleteAfterStop(SWIFI_DMA_OWNER *Owner);

#endif
