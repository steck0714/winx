/* SPDX-License-Identifier: GPL-2.0-only
 * Iowa/Aula USB source supplies + BM92T IRQ. No direct GPIO/I2C MMIO.
 * The firmware XSTA handoff guarantees PX3/PK5 outputs low, charger not OTG.
 * Shared sources: Switchroot cf785c4 DTS, kernel 2d0059f bm92txx/bq2419x.
 */
static NTSTATUS SwBatGpioWrite(WDFIOTARGET Target, UCHAR Value)
{
    WDF_MEMORY_DESCRIPTOR In, Out;
    WDF_REQUEST_SEND_OPTIONS Options;
    UCHAR Echo = 0xff;
    ULONG_PTR Bytes = 0;
    if (!Target) return STATUS_DEVICE_NOT_READY;
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&In, &Value, 1);
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&Out, &Echo, 1);
    WDF_REQUEST_SEND_OPTIONS_INIT(&Options, WDF_REQUEST_SEND_OPTION_TIMEOUT);
    Options.Timeout = WDF_REL_TIMEOUT_IN_MS(500);
    NTSTATUS Status = WdfIoTargetSendIoctlSynchronously(Target, NULL,
        IOCTL_GPIO_WRITE_PINS, &In, &Out, &Options, &Bytes);
    if (NT_SUCCESS(Status) && (Bytes != 1 || Echo != Value)) Status = STATUS_DEVICE_PROTOCOL_ERROR;
    return Status;
}

static NTSTATUS SwBatPdRestoreBits(WDFIOTARGET Pd, UCHAR Reg, USHORT Mask, USHORT Original)
{
    USHORT Current, Verify;
    NTSTATUS Status = SwBatRead16(Pd, Reg, &Current);
    if (!NT_SUCCESS(Status)) return Status;
    USHORT Target = (USHORT)((Current & ~Mask) | (Original & Mask));
    UCHAR Data[2] = {(UCHAR)Target, (UCHAR)(Target >> 8)};
    if (Target != Current) Status = SwBatWriteRegs(Pd, Reg, Data, sizeof(Data));
    if (NT_SUCCESS(Status)) Status = SwBatRead16(Pd, Reg, &Verify);
    if (NT_SUCCESS(Status) && (Verify & Mask) != (Target & Mask)) Status = STATUS_DEVICE_PROTOCOL_ERROR;
    return Status;
}

/* Called while the SPB controller is still in D0 and Dev->Lock is held.
 * A failed write keeps ownership flags for a later retry; never report a
 * source release just because the software state changed to idle.
 */
static NTSTATUS SwBatB01StopPd(PSWBAT_DEVICE Dev)
{
    NTSTATUS Status = STATUS_SUCCESS;
#ifdef SWITCH_DOCK_PROTOCOL
    Status=SwBatDockStop(Dev);
    if(!NT_SUCCESS(Status))return Status;
#endif
    if (Dev->PdSupplyOwned) {
        Status = SwBatSetBqMode(Dev, Dev->ChargeInhibited ? 0 : BQ_MODE_CHARGE);
        if (NT_SUCCESS(Status)) Status = SwBatGpioWrite(Dev->VconnSupply, 0);
        if (NT_SUCCESS(Status)) Status = SwBatGpioWrite(Dev->VbusSupply, 0);
        if (!NT_SUCCESS(Status)) return Status;
        Dev->PdSupplyOwned = Dev->PdSuppliesReady = FALSE;
        Dev->Usbc = UsbcIdle;
    }
    if (Dev->PdSaved) {
        Status = SwBatPdRestoreBits(Dev->Pd, BM_CONFIG1, 3u << 14, Dev->PdSavedConfig);
        if (NT_SUCCESS(Status)) Status = SwBatPdRestoreBits(Dev->Pd, BM_VENDOR_CONFIG, 1u << 2, Dev->PdSavedVendor);
        if (!NT_SUCCESS(Status)) return Status;
        Dev->PdSaved = FALSE;
    }
    Dev->PdConfigured = FALSE;
    return Status;
}

static NTSTATUS SwBatB01StartPd(WDFDEVICE Device, PSWBAT_DEVICE Dev)
{
    NTSTATUS Status;
    UCHAR Pwr = 0, Part = 0;
    if (Dev->Connections != 3) return STATUS_SUCCESS;
    // Reconcile any incomplete previous shutdown before taking a new epoch.
    Status = SwBatB01StopPd(Dev);
    if (!NT_SUCCESS(Status)) return Status;
    Status = SwBatReadRegs(Dev->Charger, BQ_VENDOR_PART, &Part, 1);
    if (NT_SUCCESS(Status) && (Part & 0x38) != 0x28) Status = STATUS_NOT_SUPPORTED;
    if (NT_SUCCESS(Status)) Status = SwBatReadRegs(Dev->Charger, BQ_PWR_ON, &Pwr, 1);
    if (NT_SUCCESS(Status) && (Pwr & BQ_MODE_OTG)) Status = STATUS_DEVICE_BUSY;
    if (!NT_SUCCESS(Status)) return Status; // unknown active owner: do not cut its supplies
    Status = SwBatConfigurePd(Device, Dev);
    if (!NT_SUCCESS(Status)) goto fail;
    // Linux bm92txx enables these supplies for both roles: VCONN is also
    // required for cable/dock negotiation while the charger supplies VBUS.
    Dev->PdSupplyOwned = TRUE; // write failure can mean the pin did change
    Status = SwBatGpioWrite(Dev->VbusSupply, 1);
    if (!NT_SUCCESS(Status)) goto fail;
    SwBatSleepMs(10); // v_vdd5v3 regulator-enable-ramp-delay, both boards
    Status = SwBatGpioWrite(Dev->VconnSupply, 1);
    if (!NT_SUCCESS(Status)) goto fail;
    Dev->PdSuppliesReady = Dev->PdConfigured = TRUE;
    return STATUS_SUCCESS;
fail:
    {
        NTSTATUS Cleanup = SwBatB01StopPd(Dev);
        SwBatTrace(L"UsbcStartRollbackStatus", (ULONG)Cleanup);
        return NT_SUCCESS(Cleanup) ? Status : Cleanup;
    }
}

/* ALERT_REG is read-to-clear in bm92txx. Preserve every observed bit for
 * the PD/DP state machine. The ISR uses its own lock; it must not acquire
 * the lock held by battery-class request callbacks. SPB serializes each
 * register transfer, and PnP keeps the PD target open until IRQ disconnect.
 * Polling
 * still debounces roles at 500 ms, so a burst of IRQs cannot create a host.
 */
static BOOLEAN SwBatB01PdIsr(WDFINTERRUPT Interrupt, ULONG Message)
{
    PSWBAT_DEVICE Dev = SwBatGetDevice(WdfInterruptGetDevice(Interrupt));
    USHORT Alert = 0;
    UNREFERENCED_PARAMETER(Message);
    if (!Dev->PdD0 || !Dev->Pd) return FALSE;
    if (Dev->PdIrqFault) return TRUE;
    NTSTATUS Status = SwBatRead16(Dev->Pd, 0x02, &Alert);
    if (!NT_SUCCESS(Status)) {
        InterlockedExchange(&Dev->PdIrqFault,1);
        WdfWorkItemEnqueue(Dev->PdIrqWork);
        return TRUE;
    }
    InterlockedOr(&Dev->PdAlerts, Alert);
#ifdef SWITCH_DOCK_PROTOCOL
    if(Alert)WdfWorkItemEnqueue(Dev->PdIrqWork);
#endif
    return TRUE;
}

static VOID SwBatB01IrqRecover(WDFWORKITEM Work)
{
    WDFDEVICE Device=(WDFDEVICE)WdfWorkItemGetParentObject(Work);
    PSWBAT_DEVICE Dev=SwBatGetDevice(Device);
    if (!Dev->PdD0 || Dev->Stopping) return;
    if(!Dev->PdIrqFault) {
#ifdef SWITCH_DOCK_PROTOCOL
        WdfWaitLockAcquire(Dev->Lock,NULL);
        if(!Dev->Stopping)SwBatDockPoll(Dev);
        WdfWaitLockRelease(Dev->Lock);
#endif
        return;
    }
    // A failed SPB acknowledgement can leave the level asserted. Ask PnP to
    // disconnect/restart the device, which runs the normal D0/owner cleanup.
    // WdfInterruptDisable alone only calls a device mask callback; it does
    // not mask this GPIO wire, so it is not a substitute for PnP disconnect.
    SwBatTrace(L"PdIrqRestartRequested",1);
    WdfDeviceSetFailed(Device,WdfDeviceFailedAttemptRestart);
}

static NTSTATUS SwBatB01PrepareResources(WDFDEVICE Device, WDFCMRESLIST Raw, WDFCMRESLIST List)
{
    PSWBAT_DEVICE Dev = SwBatGetDevice(Device);
    PCM_PARTIAL_RESOURCE_DESCRIPTOR Irq = NULL, IrqRaw = NULL;
    Dev->GpioConnections = Dev->PdIrqCount = 0;
    Dev->Stopping = TRUE;
    for (ULONG I=0; I<WdfCmResourceListGetCount(List); ++I) {
        PCM_PARTIAL_RESOURCE_DESCRIPTOR R = WdfCmResourceListGetDescriptor(List,I);
        if (!R) continue;
        if (R->Type == CmResourceTypeConnection &&
            R->u.Connection.Class == CM_RESOURCE_CONNECTION_CLASS_GPIO &&
            R->u.Connection.Type == CM_RESOURCE_CONNECTION_TYPE_GPIO_IO) {
            LARGE_INTEGER Id; Id.LowPart=R->u.Connection.IdLowPart; Id.HighPart=(LONG)R->u.Connection.IdHighPart;
            if (Dev->GpioConnections == 0) Dev->VbusId=Id;
            else if (Dev->GpioConnections == 1) Dev->VconnId=Id;
            ++Dev->GpioConnections;
        } else if (R->Type == CmResourceTypeInterrupt) {
            Irq=R; IrqRaw=WdfCmResourceListGetDescriptor(Raw,I); ++Dev->PdIrqCount;
        }
    }
    if (Dev->Connections == 2 && !Dev->GpioConnections && !Dev->PdIrqCount) return STATUS_SUCCESS;
    if (Dev->Connections != 3 || Dev->GpioConnections != 2 || Dev->PdIrqCount != 1 || !IrqRaw)
        return STATUS_DEVICE_CONFIGURATION_ERROR;
    WDF_INTERRUPT_CONFIG Config;
    WDF_INTERRUPT_CONFIG_INIT(&Config,SwBatB01PdIsr,NULL);
    Config.PassiveHandling = TRUE;
    Config.AutomaticSerialization = FALSE;
    Config.CanWakeDevice = TRUE;
    Config.InterruptRaw=IrqRaw; Config.InterruptTranslated=Irq;
    if (!Dev->PdIrqWork) {
        WDF_WORKITEM_CONFIG Work;
        WDF_OBJECT_ATTRIBUTES Attributes;
        WDF_WORKITEM_CONFIG_INIT(&Work,SwBatB01IrqRecover);
        Work.AutomaticSerialization=FALSE;
        WDF_OBJECT_ATTRIBUTES_INIT(&Attributes); Attributes.ParentObject=Device;
        NTSTATUS Status=WdfWorkItemCreate(&Work,&Attributes,&Dev->PdIrqWork);
        if (!NT_SUCCESS(Status)) return Status;
    }
    return WdfInterruptCreate(Device,&Config,WDF_NO_OBJECT_ATTRIBUTES,&Dev->PdInterrupt);
}

static NTSTATUS SwBatB01D0Entry(WDFDEVICE Device, WDF_POWER_DEVICE_STATE Previous)
{
    PSWBAT_DEVICE Dev = SwBatGetDevice(Device);
    NTSTATUS Status = STATUS_SUCCESS;
    UNREFERENCED_PARAMETER(Previous);
    if (Dev->Connections != 3) return STATUS_SUCCESS;
    WdfWaitLockAcquire(Dev->Lock,NULL);
    if (!Dev->Charger) Status=SwBatOpenTarget(Device,Dev->ChargerId,&Dev->Charger);
    if (NT_SUCCESS(Status) && !Dev->Pd) Status=SwBatOpenTarget(Device,Dev->PdId,&Dev->Pd);
    if (NT_SUCCESS(Status) && !Dev->VbusSupply) Status=SwBatOpenTarget(Device,Dev->VbusId,&Dev->VbusSupply);
    if (NT_SUCCESS(Status) && !Dev->VconnSupply) Status=SwBatOpenTarget(Device,Dev->VconnId,&Dev->VconnSupply);
    if (NT_SUCCESS(Status)) Status=SwBatB01StartPd(Device,Dev);
    if (NT_SUCCESS(Status)) InterlockedExchange(&Dev->PdIrqFault,0);
    Dev->PdD0=NT_SUCCESS(Status);
    WdfWaitLockRelease(Dev->Lock);
    SwBatTrace(L"UsbcD0Status",(ULONG)Status);
    return Status;
}

static NTSTATUS SwBatB01D0Exit(WDFDEVICE Device, WDF_POWER_DEVICE_STATE Target)
{
    PSWBAT_DEVICE Dev = SwBatGetDevice(Device);
    UNREFERENCED_PARAMETER(Target);
    WdfWaitLockAcquire(Dev->Lock,NULL);
    Dev->Stopping=TRUE;
    WdfWaitLockRelease(Dev->Lock);
    if (Dev->PdIrqWork) WdfWorkItemFlush(Dev->PdIrqWork);
    WdfWaitLockAcquire(Dev->Lock,NULL);
    NTSTATUS Status=SwBatB01StopPd(Dev);
    Dev->PdD0=FALSE;
    WdfWaitLockRelease(Dev->Lock);
    SwBatTrace(L"UsbcD3Status",(ULONG)Status);
    return Status;
}

static NTSTATUS SwBatB01Release(WDFDEVICE Device, WDFCMRESLIST Resources)
{
    PSWBAT_DEVICE Dev = SwBatGetDevice(Device);
    NTSTATUS Status=STATUS_SUCCESS;
    UNREFERENCED_PARAMETER(Resources);
    // Interrupts are disconnected and SelfManagedIo is drained before this.
    if (Dev->PdIrqWork) WdfWorkItemFlush(Dev->PdIrqWork);
    if (Dev->PdInterrupt) { WdfObjectDelete(Dev->PdInterrupt); Dev->PdInterrupt=NULL; }
    if (Dev->PdSupplyOwned || Dev->PdSaved
#ifdef SWITCH_DOCK_PROTOCOL
        || Dev->Dock.owned
#endif
    ) {
        SwBatTrace(L"UsbcReleaseOwnershipFault",1);
        Status=STATUS_DEVICE_HARDWARE_ERROR;
    }
    WDFIOTARGET *Targets[]={&Dev->Gauge,&Dev->Charger,&Dev->Pd,&Dev->VbusSupply,&Dev->VconnSupply};
    for (ULONG I=0;I<RTL_NUMBER_OF(Targets);++I) if (*Targets[I]) {
        WdfIoTargetClose(*Targets[I]);WdfObjectDelete(*Targets[I]);*Targets[I]=NULL;
    }
    // ReleaseHardware is terminal for these translated resources, even when
    // D0Exit could not restore the hardware. Close every target; the saved
    // scalar ownership state still makes a rebalance reconcile in D0Entry.
    // The diagnostic survives removal; never turn a failed restore into OK.
    return Status;
}
