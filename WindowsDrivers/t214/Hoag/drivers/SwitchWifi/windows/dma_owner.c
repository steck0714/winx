/* SPDX-License-Identifier: GPL-2.0-only */
#include <ntifs.h> /* ZwWaitForSingleObject: join the lifetime pin on clean stop. */
#include "dma_owner.h"

#define SWIFI_DMA_TAG 'dFwS'

struct SWIFI_DMA_OWNER {
    PDMA_ADAPTER Adapter;
    PDEVICE_OBJECT Pdo;
    HANDLE Thread;
    KEVENT Retired;
    KMUTEX Lock;
    LIST_ENTRY Buffers;
    ULONG Count;
    BOOLEAN Closing;
};

/* The supported board exposes one WFI0 endpoint. Keep this claim until an
 * owner actually releases its HAL allocations; WDF parent deletion is not
 * release authority. The image pin also preserves this claim after failure. */
static volatile LONG SwifiDmaClaimed;

static VOID SwifiDmaLifetime(PVOID Context)
{
    SWIFI_DMA_OWNER *Owner = Context;
    (VOID)KeWaitForSingleObject(&Owner->Retired, Executive, KernelMode, FALSE, NULL);
    /* IoCreateSystemThread releases its driver reference after returning. */
}

NTSTATUS SwifiDmaCreate(WDFDEVICE Device, ULONG MaximumLength, SWIFI_DMA_OWNER **Result)
{
    DEVICE_DESCRIPTION Description = {0};
    OBJECT_ATTRIBUTES Attributes;
    ULONG MapRegisters = 0;
    NTSTATUS Status = STATUS_INSUFFICIENT_RESOURCES;
    SWIFI_DMA_OWNER *Owner;
    *Result = NULL;
    if (InterlockedCompareExchange(&SwifiDmaClaimed, 1, 0) != 0)
        return STATUS_DEVICE_NOT_READY;
    Owner = ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(*Owner), SWIFI_DMA_TAG);
    if (!Owner) goto FailedClaim;
    KeInitializeMutex(&Owner->Lock, 0);
    KeInitializeEvent(&Owner->Retired, NotificationEvent, FALSE);
    InitializeListHead(&Owner->Buffers);
    Owner->Pdo = WdfDeviceWdmGetPhysicalDevice(Device);
    if (!Owner->Pdo) {
        Status = STATUS_INVALID_DEVICE_STATE;
        goto FailedOwner;
    }
    ObReferenceObject(Owner->Pdo);

    /* Match the old KMDF 32-bit scatter/gather common-buffer adapter. Common
     * buffers used the read-side adapter; no WDF DMA transactions are used.
     * HAL retains responsibility for logical mappings and ACPI _CCA caching.
     * Do not replace its address with MmGetPhysicalAddress or an AFI bypass. */
    Description.Version = DEVICE_DESCRIPTION_VERSION3;
    Description.Master = TRUE;
    Description.ScatterGather = TRUE;
    Description.Dma32BitAddresses = TRUE;
    Description.DmaAddressWidth = 32;
    Description.InterfaceType = PCIBus;
    Description.MaximumLength = MaximumLength;
    Owner->Adapter = IoGetDmaAdapter(Owner->Pdo, &Description, &MapRegisters);
    if (!Owner->Adapter) goto FailedPdo;
    InitializeObjectAttributes(&Attributes, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    Status = IoCreateSystemThread(WdfDriverWdmGetDriverObject(WdfDeviceGetDriver(Device)),
        &Owner->Thread, SYNCHRONIZE, &Attributes, NULL, NULL, SwifiDmaLifetime, Owner);
    if (!NT_SUCCESS(Status)) goto FailedAdapter;
    *Result = Owner;
    return STATUS_SUCCESS;

FailedAdapter:
    Owner->Adapter->DmaOperations->PutDmaAdapter(Owner->Adapter);
FailedPdo:
    ObDereferenceObject(Owner->Pdo);
FailedOwner:
    ExFreePoolWithTag(Owner, SWIFI_DMA_TAG);
FailedClaim:
    InterlockedExchange(&SwifiDmaClaimed, 0);
    return Status;
}

NTSTATUS SwifiDmaAllocate(SWIFI_DMA_OWNER *Owner, SIZE_T Length, SWIFI_DMA_BUFFER **Result)
{
    NTSTATUS Status = STATUS_INSUFFICIENT_RESOURCES;
    SWIFI_DMA_BUFFER *Buffer;
    *Result = NULL;
    if (!Owner || !Length || Length > MAXULONG - PAGE_SIZE)
        return STATUS_INVALID_PARAMETER;
    Buffer = ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(*Buffer), SWIFI_DMA_TAG);
    if (!Buffer) return Status;
    (VOID)KeWaitForSingleObject(&Owner->Lock, Executive, KernelMode, FALSE, NULL);
    if (Owner->Closing) {
        Status = STATUS_DEVICE_NOT_READY;
        goto Failed;
    }
    Buffer->Owner = Owner;
    Buffer->Length = (ULONG)Length;
    Buffer->Memory = Owner->Adapter->DmaOperations->AllocateCommonBuffer(
        Owner->Adapter, Buffer->Length, &Buffer->Logical, TRUE);
    if (!Buffer->Memory) goto Failed;
    /* Current HAL common buffers are page aligned, as the old KMDF 1.33
     * implementation required. Retain the existing 64-byte/32-bit checks. */
    if (((ULONG_PTR)Buffer->Memory & 63u) || (Buffer->Logical.QuadPart & 63u) ||
        Buffer->Logical.QuadPart < 0 || (ULONGLONG)Buffer->Logical.QuadPart > MAXULONG ||
        Length - 1 > MAXULONG - (ULONGLONG)Buffer->Logical.QuadPart) {
        Owner->Adapter->DmaOperations->FreeCommonBuffer(Owner->Adapter, Buffer->Length,
            Buffer->Logical, Buffer->Memory, TRUE);
        Status = STATUS_CONFLICTING_ADDRESSES;
        goto Failed;
    }
    RtlZeroMemory(Buffer->Memory, Length);
    InsertTailList(&Owner->Buffers, &Buffer->Link);
    ++Owner->Count;
    *Result = Buffer;
    KeReleaseMutex(&Owner->Lock, FALSE);
    return STATUS_SUCCESS;
Failed:
    KeReleaseMutex(&Owner->Lock, FALSE);
    ExFreePoolWithTag(Buffer, SWIFI_DMA_TAG);
    return Status;
}

VOID SwifiDmaFreeAfterStop(SWIFI_DMA_BUFFER *Buffer)
{
    SWIFI_DMA_OWNER *Owner;
    if (!Buffer) return;
    Owner = Buffer->Owner;
    (VOID)KeWaitForSingleObject(&Owner->Lock, Executive, KernelMode, FALSE, NULL);
    Owner->Adapter->DmaOperations->FreeCommonBuffer(Owner->Adapter, Buffer->Length,
        Buffer->Logical, Buffer->Memory, TRUE);
    RemoveEntryList(&Buffer->Link);
    NT_ASSERT(Owner->Count != 0);
    --Owner->Count;
    KeReleaseMutex(&Owner->Lock, FALSE);
    ExFreePoolWithTag(Buffer, SWIFI_DMA_TAG);
}

NTSTATUS SwifiDmaDeleteAfterStop(SWIFI_DMA_OWNER *Owner)
{
    if (!Owner) return STATUS_SUCCESS;
    (VOID)KeWaitForSingleObject(&Owner->Lock, Executive, KernelMode, FALSE, NULL);
    Owner->Closing = TRUE;
    if (Owner->Count != 0 || !IsListEmpty(&Owner->Buffers)) {
        KeReleaseMutex(&Owner->Lock, FALSE);
        return STATUS_INVALID_DEVICE_STATE;
    }
    KeReleaseMutex(&Owner->Lock, FALSE);
    KeSetEvent(&Owner->Retired, IO_NO_INCREMENT, FALSE);
    (VOID)ZwWaitForSingleObject(Owner->Thread, FALSE, NULL);
    ZwClose(Owner->Thread);
    Owner->Adapter->DmaOperations->PutDmaAdapter(Owner->Adapter);
    ObDereferenceObject(Owner->Pdo);
    ExFreePoolWithTag(Owner, SWIFI_DMA_TAG);
    InterlockedExchange(&SwifiDmaClaimed, 0);
    return STATUS_SUCCESS;
}
