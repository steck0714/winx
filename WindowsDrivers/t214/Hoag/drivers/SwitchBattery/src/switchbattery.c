/*
 * Nintendo Switch battery miniclass driver (battc), KMDF.
 *
 * ACPI device BAT0 (ACPI\SWOA0301) has two I2cSerialBus connections on I2C1:
 *   0: MAX17050 fuel gauge (0x36): RepSOC 0x06 (1/256 %), VCELL 0x09
 *      (bits 15:3 x 0.625 mV), Current 0x0A (signed, calibrated 156.25 uA
 *      per LSB on the Switch's 5 mOhm / 2x-gain board), Temp 0x08
 *   1: BQ24193 charger (0x6B): SYS_STAT 0x08 (VBUS_STAT 7:6: 1 USB host,
 *      2 adapter, 3 OTG; CHRG_STAT 5:4: 1 pre, 2 fast, 3 done; PG bit 2)
 * Capacity is reported relative (0-100 %), like the gauge's RepSOC. Values
 * and register meanings match what UEFI R363+ prints on the device.
 * The structure follows Microsoft's SimBatt sample.
 *
 * v4: connection 2 (UEFI R378+) is the BM92T USB-C PD controller (0x18).
 * UEFI only sets the USB-C role once at boot, so a device plugged in under
 * Windows got no VBUS. Every 500 ms this driver now repeats UEFI's decision
 * (3 equal samples in a row):
 *   host (INSERT+SRC_MODE+OTG_INSERT, no VBUS from the partner): BQ REG01 OTG,
 *     i.e. the Switch supplies VBUS; unplug turns it off again
 *   sink (INSERT+VSAFE+!SRC_MODE+!DFP, a charger hub): charge mode, input
 *     limit from the PD contract, DR_SWAP to host when the source is DRD
 *     (the same steps as UEFI R363ConfigureSink)
 * VBUS is never enabled while the partner supplies power (VSAFE or BQ
 * VBUS_STAT set). XUSB itself is left running by UEFI R378 in every case.
 *
 * v6: a USB stick plugged in directly stopped being seen after many
 * plug-ins, until a reboot. The BQ boost stops on its own on an overload
 * (inrush at plug-in) and stays off: REG09 BOOST_FAULT, REG08 VBUS_STAT no
 * longer 3 (OTG), while REG01 still says OTG, so the state machine stayed in
 * host with no VBUS. In host the driver now checks REG08/REG09 every poll;
 * after 2 bad polls it turns the boost off and on again (REG01 charge, then
 * OTG), at most 3 times in a row and then once every 5 s. When a partner is
 * inserted but neither role is taken for 5 s, STATUS1/2 are traced.
 */
#include <ntddk.h>
#include <ntstrsafe.h>
#include <wdf.h>
#include <batclass.h>
#include <spb.h>
#ifdef SWITCH_B01_BATTERY
#include <gpio.h>
#endif
#include "usb_pd.h"
#include "bm92_dock.h"
#include "dock_ioctl.h"
#define SWITCH_DOCK_PROTOCOL 1
#include "gauge_telemetry.h"
#include "board_charge.h"
#define SWITCH_BOARD_CHARGING 1

#define GAUGE_REPSOC   0x06
#define GAUGE_TEMP     0x08
#define GAUGE_VCELL    0x09
#define GAUGE_CURRENT  0x0A
#define CHARGER_SYSSTAT 0x08
#define BATTERY_TAG    1
#define POLL_MS        2000

/* BM92T (Linux bm92txx / UEFI R288-R363) */
#define BM_STATUS1       0x03
#define BM_STATUS2       0x04
#define BM_COMMAND       0x05
#define BM_READ_PDOS_SRC 0x08
#define BM_CURRENT_PDO   0x28
#define BM_CURRENT_RDO   0x2B
#define BM_CONFIG1       0x06
#define BM_VENDOR_CONFIG 0x1A
#define BM_FW_TYPE       0x4B
#define BM_FW_REV        0x4C
#define BM_INSERT        (1u << 7)
#define BM_VSAFE         (1u << 10)
#define BM_SRC_MODE      (1u << 12)
#define BM_CMD_BUSY      (1u << 13)
#define BM_SPDSNK        (1u << 14)
#define BM_OTG_INSERT    (1u << 13)     /* STATUS2 */
#define BM_DR_SHIFT      8
#define BM_DR_UFP        1u
#define BM_DR_DFP        2u
#define BM_DR_SWAP_CMD   0x1818u
#define BM_PDO_DRD       (1u << 25)
/* BQ24193 */
#define BQ_INPUT_SRC     0x00
#define BQ_PWR_ON        0x01
#define BQ_CHARGE_CURRENT 0x02
#define BQ_TERM_TIMER    0x05
#define BQ_VENDOR_PART   0x0A
#define BQ_HIZ           0x80u
#define BQ_IINLIM_MASK   0x07u
#define BQ_RESET_BITS    0xC0u
#define BQ_MODE_MASK     0x30u
#define BQ_MODE_CHARGE   0x10u
#define BQ_MODE_OTG      0x20u
#define BQ_WATCHDOG_MASK 0x30u
#define BQ_TERMINATION_ENABLE 0x80u
#define BQ_SAFETY_TIMER_ENABLE 0x08u
#define BQ_SAFETY_TIMER_MASK 0x06u
#define BQ_SAFETY_TIMER_8H 0x02u
#define BQ_FORCE_20_PERCENT 0x01u
#define USBC_POLL_MS     500
#define USBC_STREAK      3
#define BQ_FAULT         0x09
#define BQ_BOOST_FAULT   0x40u
#define BQ_VBUS_OTG      3u
#define USBC_BOOST_BAD   2              /* bad polls before the boost is restarted */
#define USBC_BOOST_QUICK 3              /* quick restarts, then one every USBC_BOOST_WAIT polls */
#define USBC_BOOST_WAIT  10
#define USBC_STUCK_POLLS 10

typedef enum _USBC_STATE { UsbcIdle = 0, UsbcHost = 1, UsbcSink = 2 } USBC_STATE;

typedef struct _SWBAT_DEVICE {
    WDFIOTARGET Gauge;
    WDFIOTARGET Charger;
    WDFIOTARGET Pd;
    LARGE_INTEGER GaugeId, ChargerId, PdId;
    ULONG Connections, PdBoard;
    BOOLEAN PdConfigured;
    WDFWAITLOCK Lock;
    WDFWAITLOCK ClassLock;
    PVOID ClassHandle;
    WDFTIMER Timer;
    WDFTIMER UsbcTimer;
    volatile BOOLEAN Stopping;
    volatile LONG TimerRuns;
    BATTERY_STATUS Last;
    USBC_STATE Usbc;
    ULONG HostStreak, SinkStreak, GoneStreak;
    ULONG UsbcChanges;
    ULONG BoostBad, BoostRestartsInRow, BoostWait, BoostRestarts;
    ULONG StuckPolls;
    ULONG ChargeLimit;
    BOOLEAN ChargeInhibited;
    BOOLEAN ChargeLimitInitialized;
    BOOLEAN SuspendChargeDisabled;
    NTSTATUS LastLimitStatus;
    SWBAT_TELEMETRY_STATUS Telemetry;
    ULONGLONG TelemetryTime;
    SWBAT_BOARD_CHARGE_STATE BoardCharge;
    SWDOCK_STATE Dock;
    ULONGLONG DockTime,DockCurrentDue;
    NTSTATUS DockStatus,DockLastError;
    BOOLEAN DockFault,DockConnected;
    USHORT DockAlerts;
#ifdef SWITCH_B01_BATTERY
    WDFIOTARGET VbusSupply, VconnSupply;
    LARGE_INTEGER VbusId, VconnId;
    WDFINTERRUPT PdInterrupt;
    WDFWORKITEM PdIrqWork;
    ULONG GpioConnections, PdIrqCount;
    volatile LONG PdAlerts, PdIrqFault;
    USHORT PdSavedConfig, PdSavedVendor;
    BOOLEAN PdSaved, PdSuppliesReady, PdSupplyOwned;
    volatile BOOLEAN PdD0;
#endif
} SWBAT_DEVICE, *PSWBAT_DEVICE;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(SWBAT_DEVICE, SwBatGetDevice)

typedef struct _SWBAT_TIMER {
    WDFDEVICE Device;
} SWBAT_TIMER, *PSWBAT_TIMER;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(SWBAT_TIMER, SwBatGetTimer)

DRIVER_INITIALIZE DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD SwBatEvtDeviceAdd;
EVT_WDF_DEVICE_PREPARE_HARDWARE SwBatEvtPrepareHardware;
EVT_WDF_DEVICE_SELF_MANAGED_IO_INIT SwBatEvtSelfManagedIoInit;
EVT_WDF_DEVICE_SELF_MANAGED_IO_SUSPEND SwBatEvtSelfManagedIoSuspend;
EVT_WDF_DEVICE_SELF_MANAGED_IO_RESTART SwBatEvtSelfManagedIoRestart;
EVT_WDF_DEVICE_SELF_MANAGED_IO_CLEANUP SwBatEvtSelfManagedIoCleanup;
EVT_WDF_IO_QUEUE_IO_DEVICE_CONTROL SwBatEvtIoDeviceControl;
EVT_WDFDEVICE_WDM_IRP_PREPROCESS SwBatPreprocessDeviceControl;
EVT_WDF_TIMER SwBatEvtTimer;
EVT_WDF_TIMER SwBatEvtUsbcTimer;
BCLASS_QUERY_TAG_CALLBACK SwBatQueryTag;
BCLASS_QUERY_INFORMATION_CALLBACK SwBatQueryInformation;
BCLASS_SET_INFORMATION_CALLBACK SwBatSetInformation;
BCLASS_QUERY_STATUS_CALLBACK SwBatQueryStatus;
BCLASS_SET_STATUS_NOTIFY_CALLBACK SwBatSetStatusNotify;
BCLASS_DISABLE_STATUS_NOTIFY_CALLBACK SwBatDisableStatusNotify;

/* ------------------------------------------------------------ diagnostics */

static WCHAR SwBatParamsPath[256];

static VOID SwBatTrace(PCWSTR Name, ULONG Value)
{
    if (SwBatParamsPath[0] != L'\0' && KeGetCurrentIrql() == PASSIVE_LEVEL) {
        (VOID)RtlWriteRegistryValue(RTL_REGISTRY_ABSOLUTE, SwBatParamsPath, Name, REG_DWORD, &Value, sizeof(Value));
    }
}

static ULONG SwBatReadParam(PCWSTR Name, ULONG Default)
{
    ULONG Value = Default;
    RTL_QUERY_REGISTRY_TABLE Table[2];

    if (SwBatParamsPath[0] == L'\0') {
        return Default;
    }
    RtlZeroMemory(Table, sizeof(Table));
    Table[0].Flags = RTL_QUERY_REGISTRY_DIRECT | RTL_QUERY_REGISTRY_TYPECHECK;
    Table[0].Name = (PWSTR)Name;
    Table[0].EntryContext = &Value;
    Table[0].DefaultType = (REG_DWORD << RTL_QUERY_REGISTRY_TYPECHECK_SHIFT) | REG_NONE;
    if (!NT_SUCCESS(RtlQueryRegistryValues(RTL_REGISTRY_ABSOLUTE, SwBatParamsPath, Table, NULL, NULL))) {
        Value = Default;
    }
    return Value;
}

/* ------------------------------------------------------------------- I2C */

static NTSTATUS SwBatOpenTarget(WDFDEVICE Device, LARGE_INTEGER Id, WDFIOTARGET *Target)
{
    WCHAR PathBuffer[64];
    UNICODE_STRING Path;
    WDF_IO_TARGET_OPEN_PARAMS Open;
    NTSTATUS Status;

    RtlInitEmptyUnicodeString(&Path, PathBuffer, sizeof(PathBuffer));
    Status = RtlUnicodeStringPrintf(&Path, L"\\Device\\RESOURCE_HUB\\%016I64x", (ULONG64)Id.QuadPart);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }
    Status = WdfIoTargetCreate(Device, WDF_NO_OBJECT_ATTRIBUTES, Target);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }
    WDF_IO_TARGET_OPEN_PARAMS_INIT_OPEN_BY_NAME(&Open, &Path, GENERIC_READ | GENERIC_WRITE);
    Status = WdfIoTargetOpen(*Target, &Open);
    if (!NT_SUCCESS(Status)) {
        WdfObjectDelete(*Target);
        *Target = NULL;
    }
    return Status;
}

/* Write the register number, then read Length bytes (repeated start). */
static NTSTATUS SwBatReadRegs(WDFIOTARGET Target, UCHAR Register, PUCHAR Data, ULONG Length)
{
    SPB_TRANSFER_LIST_AND_ENTRIES(2) Sequence;
    PSPB_TRANSFER_LIST_ENTRY Entries = Sequence.List.Transfers;
    WDF_MEMORY_DESCRIPTOR Input;
    WDF_REQUEST_SEND_OPTIONS Options;
    ULONG_PTR Bytes = 0;
    NTSTATUS Status;

    if (Target == NULL) {
        return STATUS_DEVICE_NOT_READY;
    }
    SPB_TRANSFER_LIST_INIT(&Sequence.List, 2);
    Entries[0] = SPB_TRANSFER_LIST_ENTRY_INIT_SIMPLE(SpbTransferDirectionToDevice, 0, &Register, 1);
    Entries[1] = SPB_TRANSFER_LIST_ENTRY_INIT_SIMPLE(SpbTransferDirectionFromDevice, 0, Data, Length);
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&Input, &Sequence, sizeof(Sequence));
    WDF_REQUEST_SEND_OPTIONS_INIT(&Options, WDF_REQUEST_SEND_OPTION_TIMEOUT);
    Options.Timeout = WDF_REL_TIMEOUT_IN_MS(500);
    Status = WdfIoTargetSendIoctlSynchronously(Target, NULL, IOCTL_SPB_EXECUTE_SEQUENCE, &Input, NULL, &Options, &Bytes);
    if (NT_SUCCESS(Status) && Bytes != 1 + Length) {
        Status = STATUS_DEVICE_PROTOCOL_ERROR;
    }
    return Status;
}

static NTSTATUS SwBatRead16(WDFIOTARGET Target, UCHAR Register, PUSHORT Value)
{
    UCHAR Buffer[2] = { 0, 0 };
    NTSTATUS Status = SwBatReadRegs(Target, Register, Buffer, 2);
    *Value = (USHORT)(Buffer[0] | (Buffer[1] << 8));
    return Status;
}

/* BM92 block transfers include a length byte plus <=28 payload bytes. */
static NTSTATUS SwBatWriteRegs(WDFIOTARGET Target, UCHAR Register, const UCHAR *Data, ULONG Length)
{
    UCHAR Buffer[30];
    WDF_MEMORY_DESCRIPTOR Memory;
    WDF_REQUEST_SEND_OPTIONS Options;
    ULONG_PTR Bytes = 0;
    NTSTATUS Status;

    if (Target == NULL || Data == NULL || Length == 0 || Length > 29) {
        return STATUS_INVALID_PARAMETER;
    }
    Buffer[0] = Register;
    RtlCopyMemory(&Buffer[1], Data, Length);
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&Memory, Buffer, 1 + Length);
    WDF_REQUEST_SEND_OPTIONS_INIT(&Options, WDF_REQUEST_SEND_OPTION_TIMEOUT);
    Options.Timeout = WDF_REL_TIMEOUT_IN_MS(500);
    Status = WdfIoTargetSendWriteSynchronously(Target, NULL, &Memory, NULL, &Options, &Bytes);
    if (NT_SUCCESS(Status) && Bytes != 1 + Length) {
        Status = STATUS_DEVICE_PROTOCOL_ERROR;
    }
    return Status;
}

static NTSTATUS SwBatWrite8(WDFIOTARGET Target, UCHAR Register, UCHAR Value)
{
    return SwBatWriteRegs(Target, Register, &Value, 1);
}

static VOID SwBatSleepMs(ULONG Ms)
{
    LARGE_INTEGER Delay;
    Delay.QuadPart = -(LONGLONG)Ms * 10000;
    KeDelayExecutionThread(KernelMode, FALSE, &Delay);
}

/* ------------------------------------------------------- USB-C role (v4) */

/* BQ REG01 charge configuration: BQ_MODE_CHARGE or BQ_MODE_OTG (VBUS out). */
static NTSTATUS SwBatSetBqMode(PSWBAT_DEVICE Dev, UCHAR Mode)
{
    UCHAR Pwr = 0, Verify = 0;
#ifdef SWITCH_BOARD_CHARGING
    if (Mode == BQ_MODE_CHARGE && Dev->BoardCharge.Hold) Mode = 0;
#endif
#ifdef SWITCH_B01_BATTERY
    /* All B01 role transitions, including boost retry, use the same owner.
     * REG01 reset bits are never replayed. Source/sink changes must also
     * retain the accepted user charging hold.
     */
    if (Mode == BQ_MODE_OTG && !Dev->PdSuppliesReady) return STATUS_DEVICE_NOT_READY;
    if (Mode == BQ_MODE_CHARGE && (Dev->ChargeInhibited || Dev->SuspendChargeDisabled)) Mode = 0;
#endif
    NTSTATUS Status = SwBatReadRegs(Dev->Charger, BQ_PWR_ON, &Pwr, 1);
#ifdef SWITCH_B01_BATTERY
    if (NT_SUCCESS(Status) && Mode == BQ_MODE_OTG) {
        USHORT S1=0,S2=0; UCHAR Sys=0;
        Status=SwBatRead16(Dev->Pd,BM_STATUS1,&S1);
        if (NT_SUCCESS(Status)) Status=SwBatRead16(Dev->Pd,BM_STATUS2,&S2);
        if (NT_SUCCESS(Status)) Status=SwBatReadRegs(Dev->Charger,CHARGER_SYSSTAT,&Sys,1);
        if (NT_SUCCESS(Status) &&
            ((S1 & (BM_INSERT|BM_SRC_MODE)) != (BM_INSERT|BM_SRC_MODE) ||
             !(S2 & BM_OTG_INSERT) || ((Sys>>6)&3)==1 || ((Sys>>6)&3)==2 ||
             ((S1 & BM_VSAFE) && !(Pwr & BQ_MODE_OTG)))) Status=STATUS_DEVICE_BUSY;
        if (!NT_SUCCESS(Status)) return Status;
    }
#endif
    if (NT_SUCCESS(Status)) {
        UCHAR Target = (UCHAR)((Pwr & ~(BQ_RESET_BITS | BQ_MODE_MASK)) | Mode);
#ifdef SWITCH_B01_BATTERY
        /* bq2419x_vbus_enable/disable: 1.3 A boost while sourcing, 0.5 A
         * when disabled. This is the boost field, not battery charge current. */
        if (Dev->Connections == 3) Target = (UCHAR)((Target & ~1u) | (Mode == BQ_MODE_OTG));
#endif
        Status = SwBatWrite8(Dev->Charger, BQ_PWR_ON, Target);
    }
    if (NT_SUCCESS(Status)) {
        Status = SwBatReadRegs(Dev->Charger, BQ_PWR_ON, &Verify, 1);
    }
    if (NT_SUCCESS(Status) && (Verify & BQ_MODE_MASK) != Mode) {
        Status = STATUS_DEVICE_DATA_ERROR;
    }
#ifdef SWITCH_B01_BATTERY
    if (NT_SUCCESS(Status) && Dev->Connections == 3 && (Verify & 1) != (Mode == BQ_MODE_OTG))
        Status = STATUS_DEVICE_DATA_ERROR;
    if (!NT_SUCCESS(Status) && Mode == BQ_MODE_OTG) {
        // A transport/readback failure does not prove the write had no effect.
        NTSTATUS Cleanup=SwBatSetBqMode(Dev,BQ_MODE_CHARGE);
        if (!NT_SUCCESS(Cleanup)) Dev->Usbc=UsbcHost;
        SwBatTrace(L"UsbcBoostRollbackStatus",(ULONG)Cleanup);
    }
#endif
    SwBatTrace(L"UsbcBqReg01", Verify);
    return Status;
}

#include "board_charge_io.h"
#include "charge_limit.h"

/* Nobody services the BQ watchdog; Linux sets ti,watchdog-timeout=0 too. */
static VOID SwBatDisableBqWatchdog(PSWBAT_DEVICE Dev)
{
    UCHAR Timer = 0;
    if (NT_SUCCESS(SwBatReadRegs(Dev->Charger, BQ_TERM_TIMER, &Timer, 1)) && (Timer & BQ_WATCHDOG_MASK) != 0) {
        (VOID)SwBatWrite8(Dev->Charger, BQ_TERM_TIMER, (UCHAR)(Timer & ~BQ_WATCHDOG_MASK));
    }
}

/* BQ24193 datasheet sections 8.3.3.5/6 and REG05. Switchroot's charger
 * framework enables EN_TERM later via charger_termination_configure(); this
 * driver has no such software full-charge policy. Let the chip terminate on
 * its programmed voltage/current criteria and enable its eight-hour safety
 * timeout. This applies even when ACPI supplies no optional PD connection.
 * Caller holds Dev->Lock. No charge/OTG mode, limits or JEITA setting changes.
 */
static NTSTATUS SwBatConfigureChargePolicy(PSWBAT_DEVICE Dev)
{
    UCHAR Part = 0, Current = 0, Timer = 0, Target = 0, Verify = 0;
    ULONG Before = MAXULONG, After = MAXULONG;
    NTSTATUS Status = STATUS_DEVICE_NOT_READY;
    if (Dev->Charger == NULL) goto done;
    Status = SwBatReadRegs(Dev->Charger, BQ_VENDOR_PART, &Part, 1);
    if (!NT_SUCCESS(Status)) goto done;
    if ((Part & 0x38u) != 0x28u) { Status = STATUS_NOT_SUPPORTED; goto done; }
    Status = SwBatReadRegs(Dev->Charger, BQ_CHARGE_CURRENT, &Current, 1);
    if (!NT_SUCCESS(Status)) goto done;
    /* FORCE_20PCT requires software termination per TI. Do not increase its
     * current limit or silently claim hardware termination in that mode.
     */
    if (Current & BQ_FORCE_20_PERCENT) { Status = STATUS_NOT_SUPPORTED; goto done; }
    Status = SwBatReadRegs(Dev->Charger, BQ_TERM_TIMER, &Timer, 1);
    if (!NT_SUCCESS(Status)) goto done;
    Before = Timer;
    Target = (UCHAR)((Timer & ~(BQ_WATCHDOG_MASK | BQ_SAFETY_TIMER_MASK)) |
        BQ_TERMINATION_ENABLE | BQ_SAFETY_TIMER_ENABLE | BQ_SAFETY_TIMER_8H);
    /* Do not rewrite an already configured timer on every resume. */
    if (Target != Timer) {
        Status = SwBatWrite8(Dev->Charger, BQ_TERM_TIMER, Target);
        if (!NT_SUCCESS(Status)) goto done;
    }
    Status = SwBatReadRegs(Dev->Charger, BQ_TERM_TIMER, &Verify, 1);
    if (NT_SUCCESS(Status)) {
        After = Verify;
        if (Verify != Target) Status = STATUS_DEVICE_DATA_ERROR;
    }
done:
    /* Fixed initialization results, not a periodic diagnostic or log file. */
    SwBatTrace(L"ChargeTimerBefore", Before);
    SwBatTrace(L"ChargeTimerAfter", After);
    SwBatTrace(L"ChargePolicyStatus", (ULONG)Status);
    return Status;
}

static ULONG SwBatLe32(const UCHAR *P)
{
    return (ULONG)P[0] | ((ULONG)P[1] << 8) | ((ULONG)P[2] << 16) | ((ULONG)P[3] << 24);
}

/* Charger hub attached: UEFI R363ConfigureSink. Caller holds Dev->Lock. */
static NTSTATUS SwBatConfigureSink(PSWBAT_DEVICE Dev)
{
    UCHAR Pdos[29], Cur[5], Rdo[5], In = 0;
    USHORT Status1 = 0;
    ULONG Pdo1 = 0, Pdo, Mv = 0, Ma = 0, Operating = 0, Code, I;
    unsigned LimitMa;
    BOOLEAN Contract = FALSE;
    NTSTATUS Status;

    Status = SwBatSetBqMode(Dev, BQ_MODE_CHARGE);       /* never leave VBUS out with a source attached */
    if (!NT_SUCCESS(Status)) {
        return Status;
    }
    if (NT_SUCCESS(SwBatReadRegs(Dev->Pd, BM_READ_PDOS_SRC, Pdos, sizeof(Pdos))) && Pdos[0] >= 4) {
        Pdo1 = SwBatLe32(&Pdos[1]);
    }
    for (I = 0; I < 10 && !Contract; ++I) {
        if (NT_SUCCESS(SwBatRead16(Dev->Pd, BM_STATUS1, &Status1)) && (Status1 & BM_SPDSNK) != 0 &&
            NT_SUCCESS(SwBatReadRegs(Dev->Pd, BM_CURRENT_PDO, Cur, sizeof(Cur)))) {
            Pdo = SwBatLe32(&Cur[1]);
            if ((Dev->PdBoard == SwBatErista || Cur[0] == 4) && (Pdo >> 30) == 0 && Pdo != 0) {
                Mv = ((Pdo >> 10) & 0x3FF) * 50;
                Ma = (Pdo & 0x3FF) * 10;
                Contract = TRUE;
                break;
            }
        }
        SwBatSleepMs(500);
    }
    if (Contract && SwBatUsesMarikoPd(Dev->PdBoard) &&
        NT_SUCCESS(SwBatReadRegs(Dev->Pd, BM_CURRENT_RDO, Rdo, sizeof(Rdo))) && Rdo[0] == 4) {
        ULONG Requested = SwBatLe32(&Rdo[1]);
        if (((Requested >> 28) & 7) != 0)
            Operating = ((Requested >> 10) & 0x3FF) * 10;
    }
    SwBatTrace(L"UsbcContractMv", Mv);
    SwBatTrace(L"UsbcContractMa", Ma);

    /* Data role: be DFP (USB host). Swap only when the source offers DRD, like L4T. */
    if (!SwDockBoardLanes(Dev->PdBoard) && NT_SUCCESS(SwBatRead16(Dev->Pd, BM_STATUS1, &Status1)) &&
        ((Status1 >> BM_DR_SHIFT) & 3) == BM_DR_UFP && (Pdo1 & BM_PDO_DRD) != 0) {
        UCHAR Cmd[2] = { (UCHAR)(BM_DR_SWAP_CMD & 0xFF), (UCHAR)(BM_DR_SWAP_CMD >> 8) };
        if (NT_SUCCESS(SwBatWriteRegs(Dev->Pd, BM_COMMAND, Cmd, 2))) {
            for (I = 0; I < 20; ++I) {
                SwBatSleepMs(100);
                if (NT_SUCCESS(SwBatRead16(Dev->Pd, BM_STATUS1, &Status1)) && (Status1 & BM_CMD_BUSY) == 0 &&
                    ((Status1 >> BM_DR_SHIFT) & 3) == BM_DR_DFP) {
                    break;
                }
            }
        }
    }
    SwBatTrace(L"UsbcDataRole", (Status1 >> BM_DR_SHIFT) & 3);

    Code = SwBatCurrentCode(Dev->PdBoard, Contract ? Mv : 0, Ma, Operating, &LimitMa);
    Status = SwBatReadRegs(Dev->Charger, BQ_INPUT_SRC, &In, 1);
    if (NT_SUCCESS(Status)) {
        Status = SwBatWrite8(Dev->Charger, BQ_INPUT_SRC, (UCHAR)((In & ~(BQ_HIZ | BQ_IINLIM_MASK)) | Code));
    }
    if (NT_SUCCESS(Status)) SwBatTrace(L"UsbcInputLimitMa", LimitMa);
    SwBatDisableBqWatchdog(Dev);
    if (NT_SUCCESS(Status) && Dev->ChargeLimit != SWBAT_CHARGE_LIMIT_OFF) {
        (VOID)SwBatRefreshChargeLimit(Dev);
    }
    return Status;
}

/*
 * v6: host with a partner inserted: is the BQ boost really giving VBUS?
 * REG09 latches faults, so it is read every poll (the read clears it).
 * Caller holds Dev->Lock.
 */
static VOID SwBatCheckBoost(PSWBAT_DEVICE Dev, UCHAR Sys)
{
    UCHAR Fault = 0;
    BOOLEAN Bad;
    NTSTATUS Status;

    (VOID)SwBatReadRegs(Dev->Charger, BQ_FAULT, &Fault, 1);
    Bad = ((Sys >> 6) & 3) != BQ_VBUS_OTG || (Fault & BQ_BOOST_FAULT) != 0;
    if (!Bad) {
        Dev->BoostBad = 0;
        Dev->BoostRestartsInRow = 0;
        Dev->BoostWait = 0;
        return;
    }
    if (Dev->BoostWait != 0) {
        Dev->BoostWait--;
        return;
    }
    if (++Dev->BoostBad < USBC_BOOST_BAD) {
        return;
    }
    Dev->BoostBad = 0;
    SwBatTrace(L"UsbcBoostSysStat", Sys);
    SwBatTrace(L"UsbcBoostFault", Fault);
    (VOID)SwBatSetBqMode(Dev, BQ_MODE_CHARGE);
    Status = SwBatSetBqMode(Dev, BQ_MODE_OTG);
    SwBatDisableBqWatchdog(Dev);
    SwBatTrace(L"UsbcBoostRestartStatus", (ULONG)Status);
    SwBatTrace(L"UsbcBoostRestarts", ++Dev->BoostRestarts);
    if (++Dev->BoostRestartsInRow >= USBC_BOOST_QUICK) {
        Dev->BoostWait = USBC_BOOST_WAIT;       /* a real short: do not hammer the boost */
    }
}

/* One 500 ms step of the role state machine. Caller holds Dev->Lock. */
static VOID SwBatUsbcPoll(PSWBAT_DEVICE Dev)
{
    USHORT S1 = 0, S2 = 0;
    UCHAR Sys = 0;
    BOOLEAN Inserted, HostSeen, SinkSeen, PartnerPower;
    USBC_STATE Old = Dev->Usbc;
    NTSTATUS Status;

    if (!NT_SUCCESS(SwBatRead16(Dev->Pd, BM_STATUS1, &S1)) || !NT_SUCCESS(SwBatRead16(Dev->Pd, BM_STATUS2, &S2))) {
        Dev->HostStreak = Dev->SinkStreak = 0;
        return;
    }
    if (!NT_SUCCESS(SwBatReadRegs(Dev->Charger, CHARGER_SYSSTAT, &Sys, 1))) {
        Dev->HostStreak = Dev->SinkStreak = 0;
        return;
    }
    Inserted = (S1 & BM_INSERT) != 0;
    HostSeen = (S1 & (BM_INSERT | BM_SRC_MODE)) == (BM_INSERT | BM_SRC_MODE) && (S2 & BM_OTG_INSERT) != 0;
    SinkSeen = (S1 & (BM_INSERT | BM_VSAFE)) == (BM_INSERT | BM_VSAFE) && (S1 & BM_SRC_MODE) == 0 &&
               (SwBatUsesMarikoPd(Dev->PdBoard) || ((S1 >> BM_DR_SHIFT) & 3) != BM_DR_DFP);
    PartnerPower = ((Sys >> 6) & 3) == 1 || ((Sys >> 6) & 3) == 2;     /* BQ sees input power */

    switch (Dev->Usbc) {
    case UsbcIdle:
        /* v6: inserted, but no role for a while: keep the PD state for the trace. */
        Dev->StuckPolls = Inserted ? Dev->StuckPolls + 1 : 0;
        if (Dev->StuckPolls == USBC_STUCK_POLLS) {
            SwBatTrace(L"UsbcStuckStatus1", S1);
            SwBatTrace(L"UsbcStuckStatus2", S2);
            SwBatTrace(L"UsbcStuckSysStat", Sys);
        }
        Dev->HostStreak = HostSeen ? Dev->HostStreak + 1 : 0;
        Dev->SinkStreak = SinkSeen ? Dev->SinkStreak + 1 : 0;
        if (Dev->SinkStreak >= USBC_STREAK) {
            Status = SwBatConfigureSink(Dev);
            SwBatTrace(L"UsbcSinkStatus", (ULONG)Status);
            if (NT_SUCCESS(Status)) Dev->Usbc = UsbcSink;
        } else if (Dev->HostStreak >= USBC_STREAK) {
            if ((S1 & BM_VSAFE) != 0 || PartnerPower) {
                SwBatTrace(L"UsbcVbusRefused", S1);         /* the partner already powers VBUS */
                Dev->HostStreak = 0;
            } else {
                Status = SwBatSetBqMode(Dev, BQ_MODE_OTG);
                SwBatDisableBqWatchdog(Dev);
                SwBatTrace(L"UsbcHostStatus", (ULONG)Status);
                if (NT_SUCCESS(Status)) {
                    Dev->Usbc = UsbcHost;
                    Dev->BoostBad = Dev->BoostRestartsInRow = Dev->BoostWait = 0;
                }
            }
        }
        break;
    case UsbcHost:
    case UsbcSink:
        Dev->GoneStreak = Inserted ? 0 : Dev->GoneStreak + 1;
        if (Dev->GoneStreak >= 2) {
            if (Dev->Usbc == UsbcHost) {
                Status = SwBatSetBqMode(Dev, BQ_MODE_CHARGE);
                SwBatTrace(L"UsbcVbusOffStatus", (ULONG)Status);
                if (!NT_SUCCESS(Status)) break;  /* keep ownership until the boost is off */
            }
            Dev->Usbc = UsbcIdle;
            Dev->HostStreak = Dev->SinkStreak = Dev->GoneStreak = Dev->StuckPolls = 0;
            if (Dev->ChargeLimit != SWBAT_CHARGE_LIMIT_OFF) {
                (VOID)SwBatRefreshChargeLimit(Dev);
            }
        } else if (SwBatUsesMarikoPd(Dev->PdBoard) && Dev->Usbc == UsbcSink && Inserted && HostSeen) {
            Dev->Usbc = UsbcIdle; /* Debounce the new source role before driving VBUS. */
            Dev->HostStreak = Dev->SinkStreak = 0;
        } else if (Dev->Usbc == UsbcHost && Inserted) {
            if (!HostSeen || PartnerPower) {
                Status = SwBatSetBqMode(Dev, BQ_MODE_CHARGE);
                SwBatTrace(L"UsbcVbusOffStatus", (ULONG)Status);
                if (NT_SUCCESS(Status)) {
                    Dev->Usbc = UsbcIdle;
                    Dev->HostStreak = Dev->SinkStreak = 0;
                    if (Dev->ChargeLimit != SWBAT_CHARGE_LIMIT_OFF) {
                        (VOID)SwBatRefreshChargeLimit(Dev);
                    }
                }
            } else {
                SwBatCheckBoost(Dev, Sys);
            }
        }
        break;
    }
    if (Dev->Usbc != Old) {
        SwBatTrace(L"UsbcState", Dev->Usbc);
        SwBatTrace(L"UsbcStatus1", S1);
        SwBatTrace(L"UsbcStatus2", S2);
        SwBatTrace(L"UsbcChanges", ++Dev->UsbcChanges);
    }
}

/* Windows owns the Lite PD controller. The Lite loader initializes XUSB
 * and leaves charger writes to this driver. Both source switches depend on
 * the controller's over-current protection being enabled first. */
static NTSTATUS SwBatPdClear(WDFIOTARGET Pd, UCHAR Reg, USHORT Mask)
{
    USHORT Before, After;
    NTSTATUS Status = SwBatRead16(Pd, Reg, &Before);
    if (!NT_SUCCESS(Status) || !(Before & Mask)) return Status;
    USHORT Value = (USHORT)(Before & ~Mask);
    UCHAR Buffer[2] = {(UCHAR)Value, (UCHAR)(Value >> 8)};
    Status = SwBatWriteRegs(Pd, Reg, Buffer, sizeof(Buffer));
    if (NT_SUCCESS(Status)) Status = SwBatRead16(Pd, Reg, &After);
    return NT_SUCCESS(Status) && (After & Mask) ? STATUS_DEVICE_PROTOCOL_ERROR : Status;
}

static NTSTATUS SwBatConfigurePd(WDFDEVICE Device, PSWBAT_DEVICE Dev)
{
    // PrepareHardware already validated this policy against HIDREV/ODM4.
    // Keep that board identity for the whole resource/power epoch.
    NTSTATUS Status;
    UNREFERENCED_PARAMETER(Device);
    if (Dev->PdBoard == SwBatErista) return STATUS_SUCCESS;
    if (!SwBatUsesMarikoPd(Dev->PdBoard)) return STATUS_DEVICE_CONFIGURATION_ERROR;
    USHORT Type = 0, Rev = 0;
    Status = SwBatRead16(Dev->Pd, BM_FW_TYPE, &Type);
    if (NT_SUCCESS(Status)) Status = SwBatRead16(Dev->Pd, BM_FW_REV, &Rev);
    if (!NT_SUCCESS(Status)) return Status;
    if (Type != 0x0603 || Rev <= 0x0644 || Rev == 0xFFFF) return STATUS_NOT_SUPPORTED;
#ifdef SWITCH_B01_BATTERY
    if (!Dev->PdSaved) {
        Status = SwBatRead16(Dev->Pd, BM_VENDOR_CONFIG, &Dev->PdSavedVendor);
        if (NT_SUCCESS(Status)) Status = SwBatRead16(Dev->Pd, BM_CONFIG1, &Dev->PdSavedConfig);
        if (!NT_SUCCESS(Status)) return Status;
        Dev->PdSaved = TRUE;
    }
#endif
    Status = SwBatPdClear(Dev->Pd, BM_VENDOR_CONFIG, (1u << 2));
    if (NT_SUCCESS(Status)) Status = SwBatPdClear(Dev->Pd, BM_CONFIG1, (3u << 14));
    return Status;
}

#include "dock_io.h"

#ifdef SWITCH_B01_BATTERY
#include "b01_usb.h"
#endif

/* Start state: keep what UEFI set up (VBUS out = host). Caller holds Dev->Lock. */
static VOID SwBatUsbcStart(PSWBAT_DEVICE Dev)
{
    USHORT S1 = 0;
    UCHAR Pwr = 0;

    Dev->Usbc = UsbcIdle;
    Dev->HostStreak = Dev->SinkStreak = Dev->GoneStreak = Dev->StuckPolls = 0;
    if (NT_SUCCESS(SwBatReadRegs(Dev->Charger, BQ_PWR_ON, &Pwr, 1)) && (Pwr & BQ_MODE_MASK) == BQ_MODE_OTG) {
        Dev->Usbc = UsbcHost;                       /* GoneStreak turns VBUS off if nothing is there */
    } else if (Dev->PdBoard == SwBatErista && NT_SUCCESS(SwBatRead16(Dev->Pd, BM_STATUS1, &S1)) && (S1 & BM_INSERT) != 0 &&
               (S1 & BM_SRC_MODE) == 0 && (S1 & BM_VSAFE) != 0) {
        Dev->Usbc = UsbcSink;                       /* UEFI R363 already configured charging */
    }
    SwBatTrace(L"UsbcStartState", Dev->Usbc);
    SwBatTrace(L"UsbcState", Dev->Usbc);           /* v5: otherwise a value from an earlier boot stays */
    SwBatTrace(L"UsbcStartReg01", Pwr);
    if (Dev->Usbc != UsbcHost && Dev->ChargeLimit != SWBAT_CHARGE_LIMIT_OFF) {
        (VOID)SwBatRefreshChargeLimit(Dev);
    }
}

VOID SwBatEvtUsbcTimer(WDFTIMER Timer)
{
    PSWBAT_DEVICE Dev = SwBatGetDevice(SwBatGetTimer(Timer)->Device);
    WdfWaitLockAcquire(Dev->Lock, NULL);
    if (!Dev->Stopping) {
        SwBatUsbcPoll(Dev);
#ifdef SWITCH_DOCK_PROTOCOL
        SwBatDockPoll(Dev);
#endif
        WdfTimerStart(Timer, WDF_REL_TIMEOUT_IN_MS(USBC_POLL_MS));
    }
    WdfWaitLockRelease(Dev->Lock);
}

/* Read-only telemetry piggybacks on the existing battery poll. A failure
 * invalidates power measurements without breaking charge/status management.
 * Caller holds Dev->Lock; public telemetry reads never issue I2C requests. */
static VOID SwBatSampleTelemetry(PSWBAT_DEVICE Dev, USHORT Vcell)
{
    USHORT Current=0, Gain=0, Gauge=0;
    NTSTATUS Status=SwBatRead16(Dev->Gauge,0x21,&Gauge);
    if (NT_SUCCESS(Status)) Status=SwBatRead16(Dev->Gauge,0x2e,&Gain);
    if (NT_SUCCESS(Status)) Status=SwBatRead16(Dev->Gauge,GAUGE_CURRENT,&Current);
    Dev->Telemetry.Version=SWBAT_TELEMETRY_VERSION;
    Dev->Telemetry.Flags=0;
    if (NT_SUCCESS(Status) &&
        !sw_bat_convert_telemetry(Gauge,Gain,Vcell,Current,&Dev->Telemetry))
        Status=STATUS_NOT_SUPPORTED;
    Dev->Telemetry.LastStatus=(ULONG)Status;
    if (NT_SUCCESS(Status)) Dev->TelemetryTime=KeQueryInterruptTime();
}

/* Read gauge + charger into a BATTERY_STATUS. Caller holds Dev->Lock. */
static NTSTATUS SwBatReadStatus(PSWBAT_DEVICE Dev, PBATTERY_STATUS Out)
{
    USHORT Soc = 0, Vcell = 0;
    UCHAR Sys = 0;
    ULONG Percent, VbusStat, ChrgStat;
    BOOLEAN Online;
    NTSTATUS Status;

    Status = SwBatRead16(Dev->Gauge, GAUGE_REPSOC, &Soc);
    if (NT_SUCCESS(Status)) {
        Status = SwBatRead16(Dev->Gauge, GAUGE_VCELL, &Vcell);
    }
    if (!NT_SUCCESS(Status)) {
        SwBatTrace(L"LastGaugeError", (ULONG)Status);
        Dev->Telemetry.Flags=0;
        Dev->Telemetry.LastStatus=(ULONG)Status;
        return Status;
    }
    SwBatSampleTelemetry(Dev,Vcell);
    Percent = Soc >> 8;
    if (Percent > 100) {
        Percent = 100;
    }
    (VOID)SwBatApplyChargeLimit(Dev, Percent);
    if (!NT_SUCCESS(SwBatReadRegs(Dev->Charger, CHARGER_SYSSTAT, &Sys, 1))) {
        Sys = 0;                     /* unknown: treat as on battery */
    }
    VbusStat = (Sys >> 6) & 3;
    ChrgStat = (Sys >> 4) & 3;
    Online = (VbusStat == 1 || VbusStat == 2) && (Sys & 0x04) != 0;   /* OTG (3) = Switch supplies VBUS */

    Out->PowerState = 0;
    if (Online) {
        Out->PowerState |= BATTERY_POWER_ON_LINE;
        if (ChrgStat == 1 || ChrgStat == 2) {
            Out->PowerState |= BATTERY_CHARGING;
        }
    } else {
        Out->PowerState |= BATTERY_DISCHARGING;
    }
    Out->Capacity = Percent;
    Out->Voltage = ((ULONG)(Vcell >> 3) * 625u) / 1000u;
    Out->Rate = (LONG)BATTERY_UNKNOWN_RATE;
    return STATUS_SUCCESS;
}

/* -------------------------------------------------------- battery class */

NTSTATUS SwBatQueryTag(PVOID Context, PULONG BatteryTag)
{
    PSWBAT_DEVICE Dev = (PSWBAT_DEVICE)Context;
    *BatteryTag = (Dev->Gauge != NULL) ? BATTERY_TAG : BATTERY_TAG_INVALID;
    return (Dev->Gauge != NULL) ? STATUS_SUCCESS : STATUS_NO_SUCH_DEVICE;
}

static NTSTATUS SwBatReturn(PVOID Source, ULONG Size, PVOID Buffer, ULONG BufferLength, PULONG ReturnedLength)
{
    *ReturnedLength = Size;
    if (BufferLength < Size) {
        return STATUS_BUFFER_TOO_SMALL;
    }
    RtlCopyMemory(Buffer, Source, Size);
    return STATUS_SUCCESS;
}

NTSTATUS SwBatQueryInformation(PVOID Context, ULONG BatteryTag, BATTERY_QUERY_INFORMATION_LEVEL Level, LONG AtRate,
                               PVOID Buffer, ULONG BufferLength, PULONG ReturnedLength)
{
    PSWBAT_DEVICE Dev = (PSWBAT_DEVICE)Context;
    UNREFERENCED_PARAMETER(AtRate);

    *ReturnedLength = 0;
    if (BatteryTag != BATTERY_TAG) {
        return STATUS_NO_SUCH_DEVICE;
    }
    switch (Level) {
    case BatteryInformation: {
        BATTERY_INFORMATION Info;
        RtlZeroMemory(&Info, sizeof(Info));
        Info.Capabilities = BATTERY_SYSTEM_BATTERY | BATTERY_CAPACITY_RELATIVE;
        Info.Technology = 1;                       /* rechargeable */
        Info.Chemistry[0] = 'L'; Info.Chemistry[1] = 'I'; Info.Chemistry[2] = 'O'; Info.Chemistry[3] = 'N';
        Info.DesignedCapacity = 100;
        Info.FullChargedCapacity = 100;
        Info.DefaultAlert1 = 5;
        Info.DefaultAlert2 = 10;
        Info.CriticalBias = 0;
        Info.CycleCount = 0;
        return SwBatReturn(&Info, sizeof(Info), Buffer, BufferLength, ReturnedLength);
    }
    case BatteryGranularityInformation: {
        BATTERY_REPORTING_SCALE Scale = { 1, 100 };
        return SwBatReturn(&Scale, sizeof(Scale), Buffer, BufferLength, ReturnedLength);
    }
    case BatteryTemperature: {
        USHORT Raw = 0;
        ULONG Kelvin10;
        NTSTATUS Status;
        WdfWaitLockAcquire(Dev->Lock, NULL);
        Status = Dev->Stopping ? STATUS_DEVICE_NOT_READY :
            SwBatRead16(Dev->Gauge, GAUGE_TEMP, &Raw);
        WdfWaitLockRelease(Dev->Lock);
        if (!NT_SUCCESS(Status)) {
            return Status;
        }
        Kelvin10 = (ULONG)((((LONG)(SHORT)Raw) * 10) / 256 + 2732);
        return SwBatReturn(&Kelvin10, sizeof(Kelvin10), Buffer, BufferLength, ReturnedLength);
    }
    case BatteryEstimatedTime: {
        ULONG Time = BATTERY_UNKNOWN_TIME;
        return SwBatReturn(&Time, sizeof(Time), Buffer, BufferLength, ReturnedLength);
    }
    case BatteryDeviceName: {
        static const WCHAR Name[] = L"Nintendo Switch Battery";
        return SwBatReturn((PVOID)Name, sizeof(Name), Buffer, BufferLength, ReturnedLength);
    }
    case BatteryManufactureName: {
        static const WCHAR Name[] = L"Nintendo";
        return SwBatReturn((PVOID)Name, sizeof(Name), Buffer, BufferLength, ReturnedLength);
    }
    case BatteryUniqueID: {
        static const WCHAR Name[] = L"SwitchBAT0";
        return SwBatReturn((PVOID)Name, sizeof(Name), Buffer, BufferLength, ReturnedLength);
    }
    default:
        return STATUS_INVALID_DEVICE_REQUEST;
    }
}

NTSTATUS SwBatSetInformation(PVOID Context, ULONG BatteryTag, BATTERY_SET_INFORMATION_LEVEL Level, PVOID Buffer)
{
    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(BatteryTag);
    UNREFERENCED_PARAMETER(Level);
    UNREFERENCED_PARAMETER(Buffer);
    return STATUS_NOT_SUPPORTED;
}

NTSTATUS SwBatQueryStatus(PVOID Context, ULONG BatteryTag, PBATTERY_STATUS BatteryStatus)
{
    PSWBAT_DEVICE Dev = (PSWBAT_DEVICE)Context;
    NTSTATUS Status;
    if (BatteryTag != BATTERY_TAG) {
        return STATUS_NO_SUCH_DEVICE;
    }
    WdfWaitLockAcquire(Dev->Lock, NULL);
    /* battc enters before KMDF queue power management. A stopped query must
     * neither issue SPB requests nor undo the suspend charging hold. */
    Status = Dev->Stopping ? STATUS_DEVICE_NOT_READY :
        SwBatReadStatus(Dev, BatteryStatus);
    if (NT_SUCCESS(Status)) {
        Dev->Last = *BatteryStatus;
    }
    WdfWaitLockRelease(Dev->Lock);
    return Status;
}

/* Status changes are found by the poll timer, which calls BatteryClassStatusNotify. */
NTSTATUS SwBatSetStatusNotify(PVOID Context, ULONG BatteryTag, PBATTERY_NOTIFY BatteryNotify)
{
    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(BatteryNotify);
    return (BatteryTag == BATTERY_TAG) ? STATUS_SUCCESS : STATUS_NO_SUCH_DEVICE;
}

NTSTATUS SwBatDisableStatusNotify(PVOID Context)
{
    UNREFERENCED_PARAMETER(Context);
    return STATUS_SUCCESS;
}

VOID SwBatEvtTimer(WDFTIMER Timer)
{
    PSWBAT_DEVICE Dev = SwBatGetDevice(SwBatGetTimer(Timer)->Device);
    BATTERY_STATUS Now;
    BOOLEAN Changed = FALSE;

    WdfWaitLockAcquire(Dev->Lock, NULL);
    if (Dev->Stopping) {
        WdfWaitLockRelease(Dev->Lock);
        return;
    }
    if (NT_SUCCESS(SwBatReadStatus(Dev, &Now))) {
        Changed = (Now.PowerState != Dev->Last.PowerState) || (Now.Capacity != Dev->Last.Capacity);
        SwBatTrace(L"LastPowerState", Now.PowerState);
        SwBatTrace(L"LastCapacity", Now.Capacity);
        SwBatTrace(L"LastVoltage", Now.Voltage);
    }
    WdfTimerStart(Timer, WDF_REL_TIMEOUT_IN_MS(POLL_MS));
    WdfWaitLockRelease(Dev->Lock);
    SwBatTrace(L"TimerRuns", (ULONG)InterlockedIncrement(&Dev->TimerRuns));
    if (Changed && Dev->ClassHandle != NULL) {
        (VOID)BatteryClassStatusNotify(Dev->ClassHandle);
    }
}

/* ------------------------------------------------------------------- PnP */

static NTSTATUS SwBatSelectBoard(WDFDEVICE Device, PSWBAT_DEVICE Dev)
{
    WDFKEY Key;
    DECLARE_CONST_UNICODE_STRING(Name, L"PdBoard");
    ULONG Id[2];
    const ULONGLONG Physical[2] = {0x70000804ULL, 0x7000f9d8ULL};
    NTSTATUS Status = WdfDeviceOpenRegistryKey(Device, PLUGPLAY_REGKEY_DRIVER,
        KEY_QUERY_VALUE, WDF_NO_OBJECT_ATTRIBUTES, &Key);
    if (!NT_SUCCESS(Status)) return Status;
    Status = WdfRegistryQueryULong(Key, &Name, &Dev->PdBoard);
    WdfRegistryClose(Key);
    if (!NT_SUCCESS(Status)) return Status;
#ifdef SWITCH_B01_BATTERY
    if (Dev->PdBoard!=SwBatIowa && Dev->PdBoard!=SwBatAula) return STATUS_DEVICE_CONFIGURATION_ERROR;
#else
    if (Dev->PdBoard!=SwBatErista && Dev->PdBoard!=SwBatLite) return STATUS_DEVICE_CONFIGURATION_ERROR;
#endif
    for (ULONG i=0;i<2;++i) {
        PHYSICAL_ADDRESS Address; Address.QuadPart=Physical[i];
        PULONG Map=MmMapIoSpace(Address,sizeof(ULONG),MmNonCached);
        if (!Map) return STATUS_INSUFFICIENT_RESOURCES;
        Id[i]=READ_REGISTER_ULONG(Map);
        MmUnmapIoSpace(Map,sizeof(ULONG));
    }
    if (!SwBatBoardMatches(Dev->PdBoard,Id[0],Id[1])) return STATUS_DEVICE_CONFIGURATION_ERROR;
    SwBatTrace(L"BatteryBoard", Dev->PdBoard);
    return STATUS_SUCCESS;
}

NTSTATUS SwBatEvtPrepareHardware(WDFDEVICE Device, WDFCMRESLIST Raw, WDFCMRESLIST Translated)
{
    PSWBAT_DEVICE Dev = SwBatGetDevice(Device);
    ULONG Count = WdfCmResourceListGetCount(Translated), Index;
    UNREFERENCED_PARAMETER(Raw);

    NTSTATUS BoardStatus=SwBatSelectBoard(Device,Dev);
    if (!NT_SUCCESS(BoardStatus)) return BoardStatus;
    Dev->Stopping=TRUE;
    RtlZeroMemory(&Dev->BoardCharge,sizeof(Dev->BoardCharge));
    Dev->BoardCharge.Hold=TRUE;
    Dev->Connections = 0;
    for (Index = 0; Index < Count; ++Index) {
        PCM_PARTIAL_RESOURCE_DESCRIPTOR Desc = WdfCmResourceListGetDescriptor(Translated, Index);
        if (Desc != NULL && Desc->Type == CmResourceTypeConnection &&
            Desc->u.Connection.Class == CM_RESOURCE_CONNECTION_CLASS_SERIAL &&
            Desc->u.Connection.Type == CM_RESOURCE_CONNECTION_TYPE_SERIAL_I2C) {
            LARGE_INTEGER Id;
            Id.LowPart = Desc->u.Connection.IdLowPart;
            Id.HighPart = (LONG)Desc->u.Connection.IdHighPart;
            if (Dev->Connections == 0) {
                Dev->GaugeId = Id;
            } else if (Dev->Connections == 1) {
                Dev->ChargerId = Id;
            } else if (Dev->Connections == 2) {
                Dev->PdId = Id;                     /* BM92T, UEFI R378+ */
            }
            Dev->Connections++;
        }
    }
    SwBatTrace(L"I2cConnections", Dev->Connections);
    SwBatTrace(L"GaugeIdLow", Dev->GaugeId.LowPart);
    SwBatTrace(L"GaugeIdHigh", (ULONG)Dev->GaugeId.HighPart);
    SwBatTrace(L"ChargerIdLow", Dev->ChargerId.LowPart);
    Dev->ChargeLimit = SwBatReadParam(L"ChargeLimit", SWBAT_CHARGE_LIMIT_HIGH);
    RtlZeroMemory(&Dev->Telemetry,sizeof(Dev->Telemetry));
    Dev->Telemetry.Version=SWBAT_TELEMETRY_VERSION;
    Dev->Telemetry.LastStatus=(ULONG)STATUS_DEVICE_NOT_READY;
    Dev->TelemetryTime=0;
    if (!SwBatChargeLimitValid(Dev->ChargeLimit)) {
        Dev->ChargeLimit = SWBAT_CHARGE_LIMIT_HIGH;
    }
    Dev->ChargeInhibited = FALSE;
    Dev->ChargeLimitInitialized = FALSE;
    Dev->SuspendChargeDisabled = FALSE;
    Dev->LastLimitStatus = STATUS_SUCCESS;
    SwBatTrace(L"ChargeLimit", Dev->ChargeLimit);
#ifdef SWITCH_B01_BATTERY
    return SwBatB01PrepareResources(Device, Raw, Translated);
#else
    return (Dev->Connections >= 2) ? STATUS_SUCCESS : STATUS_DEVICE_CONFIGURATION_ERROR;
#endif
}

NTSTATUS SwBatEvtSelfManagedIoInit(WDFDEVICE Device)
{
    PSWBAT_DEVICE Dev = SwBatGetDevice(Device);
    BATTERY_MINIPORT_INFO Info;
    BATTERY_STATUS First;
    NTSTATUS Status;

    Status = Dev->Gauge ? STATUS_SUCCESS : SwBatOpenTarget(Device, Dev->GaugeId, &Dev->Gauge);
    SwBatTrace(L"OpenGaugeStatus", (ULONG)Status);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }
    Status = Dev->Charger ? STATUS_SUCCESS : SwBatOpenTarget(Device, Dev->ChargerId, &Dev->Charger);
    SwBatTrace(L"OpenChargerStatus", (ULONG)Status);    /* not fatal: unknown = on battery */

    WdfWaitLockAcquire(Dev->Lock, NULL);
    (VOID)SwBatConfigureChargePolicy(Dev);
    Status = SwBatReadStatus(Dev, &First);
    if (NT_SUCCESS(Status)) {
        Dev->Last = First;
    }
    WdfWaitLockRelease(Dev->Lock);
    SwBatTrace(L"FirstReadStatus", (ULONG)Status);
    if (NT_SUCCESS(Status)) {
        SwBatTrace(L"FirstCapacity", First.Capacity);
        SwBatTrace(L"FirstVoltage", First.Voltage);
        SwBatTrace(L"FirstPowerState", First.PowerState);
    }

    RtlZeroMemory(&Info, sizeof(Info));
    Info.MajorVersion = BATTERY_CLASS_MAJOR_VERSION;
    Info.MinorVersion = BATTERY_CLASS_MINOR_VERSION;
    Info.Context = Dev;
    Info.QueryTag = SwBatQueryTag;
    Info.QueryInformation = SwBatQueryInformation;
    Info.SetInformation = SwBatSetInformation;
    Info.QueryStatus = SwBatQueryStatus;
    Info.SetStatusNotify = SwBatSetStatusNotify;
    Info.DisableStatusNotify = SwBatDisableStatusNotify;
    Info.Pdo = WdfDeviceWdmGetPhysicalDevice(Device);
    Info.DeviceName = NULL;
    WdfWaitLockAcquire(Dev->ClassLock, NULL);
    Status = BatteryClassInitializeDevice(&Info, &Dev->ClassHandle);
    if (!NT_SUCCESS(Status)) Dev->ClassHandle = NULL;
    WdfWaitLockRelease(Dev->ClassLock);
    SwBatTrace(L"ClassInitStatus", (ULONG)Status);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    if (Dev->Timer == NULL) {
        WDF_TIMER_CONFIG TimerConfig;
        WDF_OBJECT_ATTRIBUTES Attributes;
        /* v3: v2 used a periodic passive-level timer, which never ran (no
         * LastPowerState trace, AC icon stuck after unplugging). KMDF does
         * not allow periodic timers at passive level, so use a one-shot
         * timer that the callback re-arms. */
        WDF_TIMER_CONFIG_INIT(&TimerConfig, SwBatEvtTimer);
        TimerConfig.AutomaticSerialization = FALSE;
        WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&Attributes, SWBAT_TIMER);
        Attributes.ParentObject = Device;
        Attributes.ExecutionLevel = WdfExecutionLevelPassive;
        Status = WdfTimerCreate(&TimerConfig, &Attributes, &Dev->Timer);
        SwBatTrace(L"TimerCreateStatus", (ULONG)Status);
        if (NT_SUCCESS(Status)) {
            SwBatGetTimer(Dev->Timer)->Device = Device;
        } else {
            Dev->Timer = NULL;
        }
    }
    /* v4: USB-C role switching, only with the BM92T connection (R378+) and the charger. */
    if (Dev->Connections >= 3 && Dev->Charger != NULL && Dev->Pd == NULL) {
        Status = SwBatOpenTarget(Device, Dev->PdId, &Dev->Pd);
        SwBatTrace(L"OpenPdStatus", (ULONG)Status);
    }
    if (Dev->Pd != NULL) {
        if (Dev->UsbcTimer == NULL) {
            WDF_TIMER_CONFIG TimerConfig;
            WDF_OBJECT_ATTRIBUTES Attributes;
            WDF_TIMER_CONFIG_INIT(&TimerConfig, SwBatEvtUsbcTimer);
            TimerConfig.AutomaticSerialization = FALSE;
            WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&Attributes, SWBAT_TIMER);
            Attributes.ParentObject = Device;
            Attributes.ExecutionLevel = WdfExecutionLevelPassive;
            Status = WdfTimerCreate(&TimerConfig, &Attributes, &Dev->UsbcTimer);
            SwBatTrace(L"UsbcTimerCreateStatus", (ULONG)Status);
            if (NT_SUCCESS(Status)) {
                SwBatGetTimer(Dev->UsbcTimer)->Device = Device;
            } else {
                Dev->UsbcTimer = NULL;
            }
        }
    }
    return SwBatEvtSelfManagedIoRestart(Device);
}

NTSTATUS SwBatEvtSelfManagedIoRestart(WDFDEVICE Device)
{
    PSWBAT_DEVICE Dev = SwBatGetDevice(Device);
    WdfWaitLockAcquire(Dev->Lock, NULL);
    // ReleaseHardware closes resource-hub targets on stop/rebalance. KMDF may
    // call Restart rather than the first-time Init for the next D0 epoch.
    NTSTATUS OpenStatus=Dev->Gauge?STATUS_SUCCESS:SwBatOpenTarget(Device,Dev->GaugeId,&Dev->Gauge);
    if(!NT_SUCCESS(OpenStatus)){WdfWaitLockRelease(Dev->Lock);return OpenStatus;}
    if(!Dev->Charger)(VOID)SwBatOpenTarget(Device,Dev->ChargerId,&Dev->Charger);
    if(Dev->Connections>=3 && Dev->Charger && !Dev->Pd)
        (VOID)SwBatOpenTarget(Device,Dev->PdId,&Dev->Pd);
    /* Keep gauge reporting available if the optional charger is inaccessible;
     * ChargePolicyStatus records the failure instead of claiming it applied.
     */
#ifdef SWITCH_DOCK_PROTOCOL
    if(Dev->Dock.owned) {
        NTSTATUS DockStatus=SwBatDockStop(Dev);
        if(!NT_SUCCESS(DockStatus)){WdfWaitLockRelease(Dev->Lock);return DockStatus;}
    }
    Dev->DockFault=FALSE;
#endif
    (VOID)SwBatConfigureChargePolicy(Dev);
    Dev->BoardCharge.SampleTime=0;
    (VOID)SwBatUpdateBoardCharge(Dev);
    Dev->Stopping = FALSE;
    if (Dev->Timer != NULL) WdfTimerStart(Dev->Timer, WDF_REL_TIMEOUT_IN_MS(POLL_MS));
    if (Dev->Pd != NULL && Dev->UsbcTimer != NULL) {
#ifdef SWITCH_B01_BATTERY
        NTSTATUS Status = Dev->PdSuppliesReady ? STATUS_SUCCESS : STATUS_DEVICE_NOT_READY;
#else
        NTSTATUS Status = SwBatConfigurePd(Device, Dev);
#endif
        Dev->PdConfigured = NT_SUCCESS(Status);
        SwBatTrace(L"UsbcSetupStatus", (ULONG)Status);
        if (Dev->PdConfigured) {
            SwBatUsbcStart(Dev);
            WdfTimerStart(Dev->UsbcTimer, WDF_REL_TIMEOUT_IN_MS(USBC_POLL_MS));
        }
    }
    WdfWaitLockRelease(Dev->Lock);
    return STATUS_SUCCESS;
}

NTSTATUS SwBatEvtSelfManagedIoSuspend(WDFDEVICE Device)
{
    PSWBAT_DEVICE Dev = SwBatGetDevice(Device);
    WdfWaitLockAcquire(Dev->Lock, NULL);
    Dev->Stopping = TRUE;
    WdfWaitLockRelease(Dev->Lock);
    if (Dev->Timer != NULL) {
        WdfTimerStop(Dev->Timer, TRUE);
    }
    if (Dev->UsbcTimer != NULL) {
        WdfTimerStop(Dev->UsbcTimer, TRUE);
    }
#ifdef SWITCH_BOARD_CHARGING
    WdfWaitLockAcquire(Dev->Lock,NULL);
    // Thermal policy is not sampled in Dx. Hold battery charging while
    // preserving the external input path; D0 takes a fresh gauge sample.
    NTSTATUS ChargeStatus=SwBatChargeHold(Dev,STATUS_SUCCESS);
    Dev->BoardCharge.SampleTime=0;
    WdfWaitLockRelease(Dev->Lock);
    SwBatTrace(L"BoardChargeSuspendStatus",(ULONG)ChargeStatus);
#endif
#ifdef SWITCH_B01_BATTERY
    if (Dev->PdIrqWork) WdfWorkItemFlush(Dev->PdIrqWork);
#endif
#ifdef SWITCH_DOCK_PROTOCOL
    WdfWaitLockAcquire(Dev->Lock,NULL);
    NTSTATUS DockStatus=SwBatDockStop(Dev);
    WdfWaitLockRelease(Dev->Lock);
    if(!NT_SUCCESS(DockStatus))return DockStatus;
#endif
    /* Switch a configured Mariko PD path back to charge mode while I2C is in D0. */
    if (Dev->PdConfigured && SwBatUsesMarikoPd(Dev->PdBoard) && Dev->Usbc == UsbcHost) {
        WdfWaitLockAcquire(Dev->Lock, NULL);
        NTSTATUS Status = SwBatSetBqMode(Dev, BQ_MODE_CHARGE);
        SwBatTrace(L"UsbcSuspendVbusStatus", (ULONG)Status);
        if (NT_SUCCESS(Status)) Dev->Usbc = UsbcIdle;
        WdfWaitLockRelease(Dev->Lock);
    }
    if (Dev->ChargeLimit != SWBAT_CHARGE_LIMIT_OFF && Dev->Charger != NULL) {
        WdfWaitLockAcquire(Dev->Lock, NULL);
        (VOID)SwBatSuspendChargeLimit(Dev);
        WdfWaitLockRelease(Dev->Lock);
    }
#ifdef SWITCH_B01_BATTERY
    WdfWaitLockAcquire(Dev->Lock, NULL);
    NTSTATUS Status = SwBatB01StopPd(Dev);
    WdfWaitLockRelease(Dev->Lock);
    return NT_SUCCESS(Status)?ChargeStatus:Status;
#else
#ifdef SWITCH_BOARD_CHARGING
    return ChargeStatus;
#else
    return STATUS_SUCCESS;
#endif
#endif
}

VOID SwBatEvtSelfManagedIoCleanup(WDFDEVICE Device)
{
    PSWBAT_DEVICE Dev = SwBatGetDevice(Device);
    WdfWaitLockAcquire(Dev->ClassLock, NULL);
    if (Dev->ClassHandle != NULL) {
        (VOID)BatteryClassUnload(Dev->ClassHandle);
        Dev->ClassHandle = NULL;
    }
    WdfWaitLockRelease(Dev->ClassLock);
}

#ifndef SWITCH_B01_BATTERY
static NTSTATUS SwBatReleaseHardware(WDFDEVICE Device,WDFCMRESLIST Resources)
{
    PSWBAT_DEVICE Dev=SwBatGetDevice(Device);
    UNREFERENCED_PARAMETER(Resources);
    WdfWaitLockAcquire(Dev->Lock,NULL);
    Dev->Stopping=TRUE;
#ifdef SWITCH_DOCK_PROTOCOL
    if(Dev->Dock.owned){WdfWaitLockRelease(Dev->Lock);return STATUS_DEVICE_HARDWARE_ERROR;}
#endif
    WDFIOTARGET *Targets[]={&Dev->Gauge,&Dev->Charger,&Dev->Pd};
    for(ULONG I=0;I<RTL_NUMBER_OF(Targets);++I)if(*Targets[I]){
        WdfIoTargetClose(*Targets[I]);WdfObjectDelete(*Targets[I]);*Targets[I]=NULL;
    }
    WdfWaitLockRelease(Dev->Lock);
    return STATUS_SUCCESS;
}
#endif

VOID SwBatEvtIoDeviceControl(WDFQUEUE Queue, WDFREQUEST Request, size_t OutputBufferLength, size_t InputBufferLength, ULONG IoControlCode)
{
    WDFDEVICE Device = WdfIoQueueGetDevice(Queue);
    PSWBAT_DEVICE Dev = SwBatGetDevice(Device);
    ULONG_PTR Bytes = 0;
    NTSTATUS Status;

    switch (IoControlCode) {
    case IOCTL_SWBAT_GET_DOCK_STATUS: {
        SWBAT_DOCK_STATUS *Out=NULL;
        Status=WdfRequestRetrieveOutputBuffer(Request,sizeof(*Out),(PVOID *)&Out,NULL);
        if(!NT_SUCCESS(Status))break;
        WdfWaitLockAcquire(Dev->Lock,NULL);
        SwBatDockSnapshot(Dev,Out);
        WdfWaitLockRelease(Dev->Lock);
        Bytes=sizeof(*Out);
        break;
    }
    case IOCTL_SWBAT_GET_TELEMETRY: {
        SWBAT_TELEMETRY_STATUS *Out=NULL;
        Status=WdfRequestRetrieveOutputBuffer(Request,sizeof(*Out),(PVOID *)&Out,NULL);
        if (!NT_SUCCESS(Status)) break;
        WdfWaitLockAcquire(Dev->Lock,NULL);
        *Out=Dev->Telemetry;
        ULONGLONG Age=Dev->TelemetryTime ?
            (KeQueryInterruptTime()-Dev->TelemetryTime)/10000u : MAXULONG;
        Out->SampleAgeMs=Age>MAXULONG ? MAXULONG : (ULONG)Age;
        if (Dev->Stopping || Out->SampleAgeMs>SWBAT_TELEMETRY_MAX_AGE_MS)
            Out->Flags&=~SWBAT_TELEMETRY_VALID;
        WdfWaitLockRelease(Dev->Lock);
        Bytes=sizeof(*Out);
        break;
    }
    case IOCTL_SWBAT_GET_CHARGE_LIMIT: {
        SWBAT_CHARGE_LIMIT_STATUS *Out = NULL;
        UNREFERENCED_PARAMETER(InputBufferLength);
        if (OutputBufferLength < sizeof(*Out)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        Status = WdfRequestRetrieveOutputBuffer(Request, sizeof(*Out), (PVOID *)&Out, NULL);
        if (!NT_SUCCESS(Status)) {
            break;
        }
        WdfWaitLockAcquire(Dev->Lock, NULL);
        Status = SwBatQueryChargeLimitStatus(Dev, Out);
        WdfWaitLockRelease(Dev->Lock);
        if (NT_SUCCESS(Status)) {
            Bytes = sizeof(*Out);
        }
        break;
    }
    case IOCTL_SWBAT_SET_CHARGE_LIMIT: {
        PULONG In = NULL;
        ULONG NewLimit = 0;
        BATTERY_STATUS Now;
        BOOLEAN Notify = FALSE;
        UNREFERENCED_PARAMETER(OutputBufferLength);
        if (InputBufferLength < sizeof(ULONG)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        Status = WdfRequestRetrieveInputBuffer(Request, sizeof(ULONG), (PVOID *)&In, NULL);
        if (!NT_SUCCESS(Status)) {
            break;
        }
        NewLimit = *In;
        WdfWaitLockAcquire(Dev->Lock, NULL);
        Status = SwBatSetChargeLimitValue(Dev, NewLimit, &Notify);
        if (NT_SUCCESS(Status) && NT_SUCCESS(SwBatReadStatus(Dev, &Now))) {
            if (Now.PowerState != Dev->Last.PowerState || Now.Capacity != Dev->Last.Capacity) {
                Notify = TRUE;
            }
            Dev->Last = Now;
        }
        WdfWaitLockRelease(Dev->Lock);
        if (NT_SUCCESS(Status)) {
            SwBatTrace(L"ChargeLimit", NewLimit);
            if (Notify && Dev->ClassHandle != NULL) {
                (VOID)BatteryClassStatusNotify(Dev->ClassHandle);
            }
        }
        break;
    }
    default:
        Status = STATUS_INVALID_DEVICE_REQUEST;
        break;
    }
    WdfRequestCompleteWithInformation(Request, Status, Bytes);
}

NTSTATUS SwBatPreprocessDeviceControl(WDFDEVICE Device, PIRP Irp)
{
    PSWBAT_DEVICE Dev = SwBatGetDevice(Device);
    NTSTATUS Status = STATUS_NOT_SUPPORTED;

    /* battc owns and completes handled IRPs, including pending status waits.
     * Give it the IRP before KMDF creates a WDFREQUEST: completing the WDM IRP
     * from EvtIoDeviceControl leaves the framework queue waiting at power-down.
     * ClassLock is separate from Lock because battc calls our I2C callbacks.
     */
    WdfWaitLockAcquire(Dev->ClassLock, NULL);
    if (Dev->ClassHandle != NULL) {
        Status = BatteryClassIoctl(Dev->ClassHandle, Irp);
    }
    WdfWaitLockRelease(Dev->ClassLock);
    if (Status == STATUS_NOT_SUPPORTED) {
        IoSkipCurrentIrpStackLocation(Irp);
        Status = WdfDeviceWdmDispatchPreprocessedIrp(Device, Irp);
    }
    return Status;
}

NTSTATUS SwBatEvtDeviceAdd(WDFDRIVER Driver, PWDFDEVICE_INIT DeviceInit)
{
    WDF_PNPPOWER_EVENT_CALLBACKS Pnp;
    WDF_OBJECT_ATTRIBUTES Attributes;
    WDF_IO_QUEUE_CONFIG QueueConfig;
    DECLARE_CONST_UNICODE_STRING(DeviceName, L"\\Device\\SwitchBattery");
    DECLARE_CONST_UNICODE_STRING(LinkName, L"\\DosDevices\\SwitchBattery");
    WDFDEVICE Device;
    PSWBAT_DEVICE Dev;
    NTSTATUS Status;
    UNREFERENCED_PARAMETER(Driver);

    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&Pnp);
    Pnp.EvtDevicePrepareHardware = SwBatEvtPrepareHardware;
    Pnp.EvtDeviceSelfManagedIoInit = SwBatEvtSelfManagedIoInit;
    Pnp.EvtDeviceSelfManagedIoSuspend = SwBatEvtSelfManagedIoSuspend;
    Pnp.EvtDeviceSelfManagedIoRestart = SwBatEvtSelfManagedIoRestart;
    Pnp.EvtDeviceSelfManagedIoCleanup = SwBatEvtSelfManagedIoCleanup;
#ifdef SWITCH_B01_BATTERY
    Pnp.EvtDeviceD0Entry = SwBatB01D0Entry;
    Pnp.EvtDeviceD0Exit = SwBatB01D0Exit;
    Pnp.EvtDeviceReleaseHardware = SwBatB01Release;
#else
    Pnp.EvtDeviceReleaseHardware = SwBatReleaseHardware;
#endif
    WdfDeviceInitSetPnpPowerEventCallbacks(DeviceInit, &Pnp);
    Status = WdfDeviceInitAssignWdmIrpPreprocessCallback(DeviceInit,
        SwBatPreprocessDeviceControl, IRP_MJ_DEVICE_CONTROL, NULL, 0);
    if (!NT_SUCCESS(Status)) return Status;
    Status = WdfDeviceInitAssignName(DeviceInit, &DeviceName);
    if (!NT_SUCCESS(Status)) return Status;

    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&Attributes, SWBAT_DEVICE);
    Status = WdfDeviceCreate(&DeviceInit, &Attributes, &Device);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }
    Dev = SwBatGetDevice(Device);
#ifdef SWITCH_B01_BATTERY
    Dev->Stopping = TRUE;
#endif
    WDF_OBJECT_ATTRIBUTES_INIT(&Attributes);
    Attributes.ParentObject = Device;
    Status = WdfWaitLockCreate(&Attributes, &Dev->Lock);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }
    Status = WdfWaitLockCreate(&Attributes, &Dev->ClassLock);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }
    Status = WdfDeviceCreateSymbolicLink(Device, &LinkName);
    SwBatTrace(L"SymbolicLinkStatus", (ULONG)Status);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE(&QueueConfig, WdfIoQueueDispatchSequential);
    QueueConfig.PowerManaged = WdfFalse;
    QueueConfig.EvtIoDeviceControl = SwBatEvtIoDeviceControl;
    WDF_OBJECT_ATTRIBUTES_INIT(&Attributes);
    Attributes.ExecutionLevel = WdfExecutionLevelPassive;
    return WdfIoQueueCreate(Device, &QueueConfig, &Attributes, WDF_NO_HANDLE);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
    WDF_DRIVER_CONFIG Config;

    if (RegistryPath->Length / sizeof(WCHAR) + 12 < RTL_NUMBER_OF(SwBatParamsPath)) {
        RtlCopyMemory(SwBatParamsPath, RegistryPath->Buffer, RegistryPath->Length);
        RtlCopyMemory(&SwBatParamsPath[RegistryPath->Length / sizeof(WCHAR)], L"\\Parameters", sizeof(L"\\Parameters"));
        (VOID)RtlCreateRegistryKey(RTL_REGISTRY_ABSOLUTE, SwBatParamsPath);
    }
    SwBatTrace(L"DriverVersion", 17);

    WDF_DRIVER_CONFIG_INIT(&Config, SwBatEvtDeviceAdd);
    return WdfDriverCreate(DriverObject, RegistryPath, WDF_NO_OBJECT_ATTRIBUTES, &Config, WDF_NO_HANDLE);
}
