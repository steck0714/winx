# Switch hardware and SoC source layout

The source tree keeps the four Switch product boards separate, even when they share a SoC family. SoC-level implementation can be reused; board power, GPIO, display, storage and radio wiring must still be selected and validated per model.

The board names and many register/resource constants below are source-derived. The current profile builds are **build verified only**; no current-build physical board-identification test is recorded. Apply the [verification labels](../../docs/verification-status.md) before treating a source constant as a measured value.

| SoC directory | Board directory | Product model | SoC identity | WinX selector |
| --- | --- | --- | --- | --- |
| `t210/Icosa/` | Icosa | Standard Switch, HAC-001 (Erista) | Tegra X1, T210 | `SWITCH_BOARD_ERISTA` |
| `t214/Iowa/` | Iowa | Battery-enhanced Switch, HAC-001-01 (Mariko) | T210B01, also called T214 | `SWITCH_BOARD_MARIKO` |
| `t214/Hoag/` | Hoag | Switch Lite, HDH-001 | T210B01 / T214 | `SWITCH_LITE_TOUCH` |
| `t214/Aula/` | Aula | Switch OLED, HEG-001 | T210B01 / T214 | `SWITCH_BOARD_OLED` |

`t214` is retained as the familiar model-family label; Hekate calls this hardware revision T210B01. Iowa, Hoag and Aula each have their own directory and compile-time profile, and none inherits another model's device setup by default. The canonical profile path is `Platforms/Switch/<SoC>/<board>/BoardProfile.h`; descriptive product aliases are build flags only and do not create parallel source folders.

Board-specific source and the shared B01 drivers now include the four-board preparation documented in [the integration record](../../docs/four-board-source-20261130.md). Icosa Wi-Fi power remains observe-only. Iowa and Aula have identification profiles but no validated Wi-Fi bring-up. Hoag has Lite-specific display/SIO ACPI and a T214 Wi-Fi supply sequence, which still requires target card profile and real-device validation.

Shared Windows ACPI additions live under `OperatingSystems/Windows/Acpi/`; Hoag-specific GPU/display/SIO ACPI lives under `t214/Hoag/Acpi/`. OS boot fragments are grouped under `OperatingSystems/{Windows,Linux,Other}/Boot/`.

Research references: [Hekate hardware-type definitions](https://github.com/CTCaer/hekate/blob/master/bdk/soc/fuse.h) lists Icosa, Iowa, Hoag and Aula, and [Hekate hardware initialization](https://github.com/CTCaer/hekate/blob/master/bdk/soc/hw_init.c) keeps Hoag-specific initialization distinct. [Switchroot's T210 platform/kernel](https://github.com/CTCaer/switch-l4t-platform-t210-nx) and [Switch-Linux device trees](https://github.com/shinyquagsire23/Switch-Linux) are source references for theoretical board resources, not proof of WinX runtime support. Forum reports are attributed to the named project and contributor; reports about a similar project are not counted as WinX results.

## Hekate board identity and GPU hand-off

The firmware reads the cached HIDREV register first and then the OEM ODM4 word on recognized T210/T210B01 silicon. The retail hardware-type bits in ODM4 are 2, 8 and 19:16. A chip/type combination outside the four profiles yields the unknown board. The Hekate SMBIOS publisher uses this result for the Type 1 product, version and SKU and the Type 2 product and version. Firmware built with a board selector checks that selector before the GPU hand-off. [Atmosphère hardware type decoder](https://github.com/Atmosphere-NX/Atmosphere/blob/3e8915011e1de89f595462d929c1cc3294470896/libraries/libexosphere/source/fuse/fuse_api.cpp#L331) · [Hekate board types](https://github.com/CTCaer/hekate/blob/8e1392df4569ac501a115867056b13c361429e9e/bdk/soc/fuse.c#L142)

| Hekate profile | GPU preparation in the local build |
| --- | --- |
| Icosa | `SWITCH_ERISTA_GPU` selects the isolation helper and T210 Windows GPU/SPB power path; `SWITCH_ERISTA_DISPLAY` adds opt-in panel resources. Runtime validation remains pending. |
| Iowa | `SWITCH_BOARD_MARIKO` builds the stand-alone `GpuHandoff.efi`. Adding `SWITCH_IOWA_GPU` publishes the existing B01 render resources and two GPU interrupts, with an Iowa-only presence check. The Windows board provider supplies power access. |
| Hoag | The Lite IRQ profile retains its existing GPU0 resources and FAN0 dependency. The deployed Windows display ACPI table is a separate component. |
| Aula | `SWITCH_BOARD_OLED` with `SWITCH_OLED_GPU` selects the GPU0 resource list from Tsunami714!'s b518089 firmware. The compiled presence method checks for T210B01 and the Aula hardware type. The shared B01 SwitchFan/SPB provider and distinct Aula battery/audio/USB resources are implemented. Panel, brightness, power and peripheral runtime behavior still require an Aula device. |

The stand-alone EFI shell app reports the board before reading its isolation state. The board gates can be tested with `EDK2_ROOT=/path/to/edk2 sh Tools/host-tests/board-id/run.sh`. The compiled DSDTs and a known Aula reference can be checked with ACPICA using the arguments shown by `python3 Tools/host-tests/board-id/check_acpi.py --help`. These tests use simulated register values.

The optional shell command `GpuHandoff.efi -pmic` reads regulator state after checking the detected board and the existing I2C5 clock/reset state. Icosa reads MAX77621 at 0x1c and MAX77620 GPIO6. On B01, the cached ODM28 phase bit selects 0x31 or 0x33 before reading MAX77812 EN_CTRL and M1_VOUT. A missing clock or failed read returns an EFI error. The output contains raw register values for later comparison with that board's hand-off and Windows owner. [Hekate regulator selection](https://github.com/CTCaer/hekate/blob/8e1392df4569ac501a115867056b13c361429e9e/bdk/power/max7762x.c) · [Icosa regulator and enable GPIO](https://github.com/CTCaer/switch-l4t-platform-t210-nx/blob/cf785c4c176499b301170d79fe57b77f365b73cd/kernel-dts/nx-platforms/tegra210-odin-pmic.dtsi#L54)

The opt-in `SWITCH_JOYCON` path publishes detachable-rail resources and excludes
the competing UART-B debug table. `SWITCH_DOCK_DISPLAY` selects the dock display
resource contract only for supported source profiles. Refer to
[`NintendoSwitch.dsc`](../../NintendoSwitch.dsc) for the exact dependencies;
these flags do not establish hardware acceptance.
