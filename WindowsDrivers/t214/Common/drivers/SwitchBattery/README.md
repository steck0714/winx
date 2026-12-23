# Iowa / Aula battery and USB-C provider (local candidate)

`switchb01battery.c` shares the Hoag battery source. SWOA0315 selects Iowa
(PdBoard=2), SWOA0316 selects Aula (PdBoard=3); HIDREV/ODM4 must agree. They
never borrow the Lite identity or its PD/temperature limits.

BAT0 always has the MAX17050 (I2C1 0x36) and BQ24193 (0x6b) SPB connections.
When the board-specific firmware USB handoff succeeds, it additionally
publishes BM92T (0x18), PX3 VBUS and PK5 VCONN GpioClx outputs, and the passive
level-low PK4 wake IRQ. Failed preparation retains the two-resource battery
profile. XUSB/UPHY preparation is shared, without PCIe lane0 ownership changes.
The helper and the private B01 XUSB image belong on the **selected Windows boot
EFI volume** under `SwitchWOA/Usb`; a Lite C-drive staging assumption is not a
substitute for that volume. The private image remains a separately hashed input.

D0 opens the existing SPB/GPIO targets, refuses an inherited charger boost,
saves controlled PD bits and enables the two supplies in source-defined order.
Suspend/stop first drains work and retires owned PD/DP commands, confirms boost
off, then lowers supplies and restores owned PD bits. Failed retirement retains
the owner and targets. Failed interrupt acknowledgement requests a PnP restart;
`WdfInterruptDisable` is not treated as masking the physical GPIO wire.

Battery15 class queries, IRP ownership, 55/85% charge limits and telemetry remain
shared. Board charging now reads the gauge calibration/POR state and implements
source temperature, ICHG/VREG, runtime JEITA, precharge/termination and timer
policy. Lower inherited/external ceilings remain effective; raw Age/Cycles are
recorded without guessing an OEM age curve or resetting the gauge. The existing
SoC charge hold composes with thermal holds, including Dx/resume. See the shared
`tests/README.md` for the exact applicability limits.

The BM92 dock path now uses this same SPB owner: bounded PDO/RDO, PS_RDY,
DR_SWAP, generic DP discovery, Nintendo alternate mode/LED/Hub requests, and
confirmed stop/exit. A failed command may have reached the controller, so bus
errors never discard command ownership. Iowa requests the source's 2-lane
assignment, Aula 4 lanes with a supported fallback. Lite does not enter this
path. IRQ work advances commands without rerunning USB role debounce. Cached
`IOCTL_SWBAT_GET_DOCK_STATUS` (48 bytes, version 1) reports protocol state; it
is **not** evidence of SOR training, monitor HPD, pixels or USB enumeration.
An old dock firmware that needs a USB device role is reported without a working
host Hub; this candidate has no XUSB gadget implementation.

Sources: Switchroot DTS `cf785c4c176499b301170d79fe57b77f365b73cd` (common
B01 PMIC/power tree, Iowa/Aula GPIO and Aula lane override), and kernel
`2d0059fd3167a8df756de2aa0489d4aa70a9fc15` (`bm92txx.c`, BQ2419x). The
DP-capable boards share only the matching source policy; Lite overrides remain
separate. The SwBatt/Swhid alternative is retained as a distinct profile. Do not
run its direct I2C/DSI owners alongside the primary SPB/KMD owners.

Local checks include `test-b01.py`, `test-b01-usb.py`, shared `test-dock.c`,
`test-dock-io.py`, charging, battery-class/IRP and USB-current controls, plus
ARM64 target builds. All are offline evidence. Physical batteries, charging,
PD/USB devices, wake/restart and per-board docking acceptance remain pending.
The SOR1/display-B graphics path is tracked separately and is not claimed by
these battery/USB tests.
