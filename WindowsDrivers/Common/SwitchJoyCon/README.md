# Detachable rail Joy-Con candidate

`switchjoycon.sys` binds only `ACPI\SWOA0910`. It shares the existing KMDF,
GpioClx and VHF mechanisms with other WinX input drivers. Hoag keeps
`switchsio.sys` / `SWOA0902` unchanged. This candidate implements wired official
left/right Joy-Con as one generic HID gamepad: two sticks, fourteen buttons and
a D-pad hat. It is not an XInput implementation, Bluetooth pairing service,
Hori controller, rumble/IMU driver or a new Lite input path.

The source-backed Windows integration is opt-in through `SWITCH_JOYCON=1` in
an actual Icosa, Iowa or Aula Hekate GPU profile with the existing explicit fan
duty. FanDxe prepares the shared battery 5V supply. JYC0 verifies PA5 and GPIO
pad power, and only resets/clocks the two dedicated UARTs. It never changes
shared PLLP, CPU/EMC rates, PMIC settings, USB-C VBUS or VCONN. The Windows
driver owns each charge-enable pin through GpioClx; stopping releases its
output after requesting low. Existing pull-down pad configuration then keeps
charging disabled. UART-B debug serial is rejected and legacy UAR2 is hidden
only for this profile to avoid a second owner. The profile also excludes the
old DBG2 table that names UART-B independently of UAR2's `_STA`. Its ACPI
package reuses every common table source; only `Dbg2.aslc` is omitted. Lite
and profiles without detachable rails retain their existing table package.

| Rail | UART / interrupt | Detect-enable TX / detect | Charge enable |
| --- | --- | --- | --- |
| Left | C, `70006200`, GSI 78 | PD1 / PE6 | PCC3 |
| Right | B, `70006040`, GSI 69 | PG0 / PH6 | PK3 |

Detection temporarily opens TX as an input, waits at least 64 ms after the
connection is established, samples the active-low detect pin, closes the GPIO
target, and explicitly restores UART SFIO. GPIO disconnect alone does not
restore it in the current Tegra GpioClx driver. Only the selected UART is reset
when switching between 1 Mbaud / one stop bit and 3 Mbaud / two stop bits.
TX/RTS inversion and hardware CTS/RTS follow the native Joy-Con sources.

The bounded parser performs wake, handshake, information and baud exchange,
disconnect/connect, report rate, read-only calibration and input mode setup.
It prefers valid user calibration, then factory calibration, then the
published Switchroot fallback. The calibration kind is recorded separately.
No pairing-key reads, firmware writes or flash writes are issued. Receive
loss, failed transitions, stuck transmission and stale reports neutralize
the affected half before reconnection. Suspend drains the passive timer,
requests charging off, attempts source-defined HCI sleep for at most 100 ms
per active rail, masks UART interrupts and gates/resets the UARTs. Resume
starts fresh detection. This candidate does not advertise wake from Joy-Con.

`JoyConState`, `JoyConLeftError` and `JoyConRightError` in the device key are
updated on state changes. There is no per-frame disk log. The packed state
contains left/right protocol phase in bytes 0/1, calibration kind in nibbles
4/5, and actual board ID in byte 3. A driver Code 0 is not proof of controller
input or physical compatibility.

Build with the existing Windows WDK/LLVM entry:

```powershell
.\Build.ps1 -OutDir .\build -NoSign
```

Host checks:

```sh
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined tests/test_protocol.c -o test-protocol
./test-protocol
python3 tests/test-lifecycle.py
```

The lifecycle check executes verbatim production functions with simulated
ACPI, KMDF, GPIO, UART and VHF boundaries. It does not emulate the Windows
kernel or physical electrical behavior. An ARM64 target build is also
required. Icosa/Iowa/Aula rail detection, calibrated input, charging, reconnect
and suspend/resume remain unverified on their corresponding hardware. Lite
compatibility is reserved for the final physical stage; no Lite evidence is
extrapolated to other boards.

Pinned sources:

- [Switchroot board DTS cf785c4](https://github.com/CTCaer/switch-l4t-platform-t210-nx/blob/cf785c4c176499b301170d79fe57b77f365b73cd/kernel-dts/nx-platforms/tegra210-odin-common.dtsi), and the B01 NX common DTS at the same commit: actual UARTs, inversion, detect pins and rail regulators.
- [Switchroot joycon-serdev 2d0059fd](https://github.com/CTCaer/switch-l4t-kernel-4.9/blob/2d0059fd3167a8df756de2aa0489d4aa70a9fc15/drivers/input/joystick/joycon-serdev.c): detection settling, flow control, protocol, calibration, suspend and resume.
- [Switchroot serial-tegra at the same commit](https://github.com/CTCaer/switch-l4t-kernel-4.9/blob/2d0059fd3167a8df756de2aa0489d4aa70a9fc15/drivers/tty/serial/serial-tegra.c): 36-byte FIFO and TX-full indication.
- [Hekate 8e1392df](https://github.com/CTCaer/hekate/blob/8e1392df4569ac501a115867056b13c361429e9e/bdk/input/joycon.c), plus `bdk/soc/{uart,clock,pinmux,gpio}.*`: wire commands, TX restore, charger pads, divider and stop bits.

The SwitchFan/SPB profile and retained SwBatt/Swhid profile are alternatives.
Do not install this rail driver alongside a direct owner of the same UARTs
and pins. Existing SwBatt/Swhid sources, artifacts and historical OLED
receipts remain retained; this candidate is not a declaration that they were
removed or intrinsically slow.
