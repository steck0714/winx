<img width="1536" height="1024" alt="winx" src="docs/images/winx-banner.png" />

# WinX for T210/T214

WinX provides UEFI firmware, ACPI tables and Hekate microSD boot profiles for Windows 11 ARM64. The original T210/Icosa and Switch Lite T214/Hoag have separate board-driver trees. [Icosa drivers](WindowsDrivers/t210/Icosa/README.md) · [Hoag drivers](WindowsDrivers/t214/Hoag/README.md) · [Board profiles](docs/switch-model-source-layout-ja.md)

## Four-board source integration

The four-board firmware and Windows driver preparation is now included in this
branch, including the 23 implementation commits through `e8e7323`. Shared
SwitchFan + SPB code supplies the preferred power path; the existing SwBatt
route remains a separately selected alternative. Icosa uses MAX77621 and
MAX77620 GPIO6; Iowa, Hoag and Aula retain their actual board identities and
source-qualified B01 branches.

| Model | Integrated preparation | Hardware status of this WinX update |
| --- | --- | --- |
| Initial Switch / Icosa | Retail board detection, SMBIOS, T210 GPU power backend, opt-in panel/dock resources and detachable-rail input | Corresponding firmware and driver combination awaits Icosa validation |
| Revised Switch / Iowa | B01 GPU rail, battery/charging, USB-C/BM92, XUSB/UPHY, audio, opt-in panel/dock and detachable-rail input | Awaits Iowa validation |
| Switch Lite / Hoag | Shared driver fixes with separate Lite SIO/display configuration and retained existing entry points | Existing GPU stack was accepted using the prior installed WinX/peripheral combination; this new firmware package was not installed in that trial |
| OLED / Aula | B01 GPU rail, battery/charging, USB-C/BM92, audio, dock resources and detachable-rail input; companion Mesa supplies the OLED DCS brightness implementation | Awaits Aula validation; Tsunami714a's separate OLED results remain attributed contributor evidence |

The published source is preparation, not a newly selected firmware baseline.
Earlier target-build and model results apply to their recorded revisions; the
latest teardown fixes and remaining IRQ/wake work are described in the
[integration record](docs/four-board-source-20261130.md), along with candidate
INF versions and the distinction from installed Lite drivers. No new build or
test was run for this publication at the requester's direction.

<a id="hardware-status"></a>

## Switch Lite hardware status

On the tested HDH-001, the **Windows 11 Lite** Hekate entry booted Windows 11 Home and trimmed Pro to the 23H2 desktop (build 22631.2861). The standard Lite profile uses Microsoft Basic Display. The owner verified the accelerated desktop, video and game results below with the cited companion Mesa builds. [Lite setup](docs/hdh001-home/README.md#firmware-build) · [Tested GPU components](https://github.com/ruje0504-2/mesa-switch-woa/blob/1cf6db16e13c34de39658641b68cdf71cabc292d/tegra-x1-wddm/docs/NVDEC_1080_D3D11VA_20261117.json) · [Verification guide](docs/verification-status.md)

The November 30 (Pacific time; December 1 UTC) GPU acceptance retained the existing
WinX firmware and board drivers. Its exact installed-file receipt confirms
**SwitchAudio 1.0.0.11** (`oem4.inf`) and **Wi-Fi 0.5.8.0** (`oem5.inf`) at Code 0.
The remaining versioned rows below retain their dated earlier observations;
they are not a fresh inventory of every peripheral. The four-board WinX
expansion is published source preparation and was not installed in this GPU trial.
[Accepted GPU and peripheral hashes](https://github.com/ruje0504-2/mesa-switch-woa/blob/d6672c8042911cfac4ce0465896e3093f73f5ab4/tegra-x1-wddm/docs/four-board-lite-20261130/permanent-permission.json).

| Feature | Result on the tested Lite |
| --- | --- |
| microSD / SDR104 / DDR200 | **0.5.1.2 / `oem90.inf` / Code 0** verified after restart, including the active SYS hash and an 8 MiB write/flush/readback check. The new trace found isolated passing taps 30 and 77 in 128 samples with no timeout; the one-tap maximum window was rejected and SDR104 recovered. DDR200 remains inactive; actual crash-dump capture remains unverified. FAT32 and the 80 GiB `WINARM` layout are retained. [Storage evidence](https://github.com/ruje0504-2/Windows-for-Switch-Drivers/blob/hdh001-winarm-bounded-write/drivers/Tegra210Sdhc/README.md#0512-installation-and-runtime-result) |
| Internal panel | Fixed 90° landscape was verified on the panel with GPU prerotation and row scan. Windows retained a 1280×720 desktop across restart on the native 720×1280 panel. DC column scan and all four orientation transitions await validation. [Display evidence](https://github.com/ruje0504-2/mesa-switch-woa/blob/1cf6db16e13c34de39658641b68cdf71cabc292d/tegra-x1-wddm/docs/ROW_SCAN_BASELINE_20261116.md) |
| Touch | Lite touch 1.0.1.2 was installed alongside GPIO 1.0.0.4 and I²C 1.0.0.5. Earlier FTM4 tests confirmed taps in Windows Setup. |
| Analog sticks and gamepad | SwitchSio **0.2.5.0** was installed in the November 12–13 inventory. Windows previously detected the built-in HID gamepad/mouse and controller input. Both sticks are exposed through generic HID; in-game use awaits testing. |
| Desktop controls | November 12–13 inventory: **SwitchSio 0.2.5.0**. Left-stick pointer, ZR/ZL clicks, Capture desktop mode and **+** On-Screen Keyboard are the existing mapping. Right-stick scrolling, R3 middle click and D-pad arrows were added in 0.2.3; they have not been revalidated on 0.2.5.0. [Button mapping](https://github.com/ruje0504-2/Windows-for-Switch-Drivers/blob/hdh001-winarm-bounded-write/drivers/SwitchSensor/README.md) |
| Accelerated desktop and Win32 Vulkan | The selected GPU source `b8bda034c02e` (production code from `287fed4d6edc`) passed Lite boot 131085 at Code 0, verified ARM64/x64/ARM64EC hardware pixels and the private x86 entry, visible LibreQuake and normal exit. Permanent GPU permission was restored. This did not replace WinX firmware. The earlier native `vkcube` run remains a separate historical result. [Current qualification](https://github.com/ruje0504-2/mesa-switch-woa/blob/d6672c8042911cfac4ce0465896e3093f73f5ab4/tegra-x1-wddm/docs/four-board-lite-20261130/qualification.json) |
| H.264 video | D3D11VA/NVDEC passed paced six-frame window tests at 720p and 1080p on their respective GPU builds. All six frames in each run matched the decode reference. The 1080p window closed to the desktop. Sustained playback and load-related restarts remain open. [720p run](https://github.com/ruje0504-2/mesa-switch-woa/blob/1cf6db16e13c34de39658641b68cdf71cabc292d/tegra-x1-wddm/docs/NVDEC_720_COMPOSITOR_OPEN_20261117.json) · [1080p run](https://github.com/ruje0504-2/mesa-switch-woa/blob/1cf6db16e13c34de39658641b68cdf71cabc292d/tegra-x1-wddm/docs/NVDEC_1080_D3D11VA_20261117.json) |
| Direct3D games | PAL4 now starts and reaches a scene after the GM20B paging fix; Warcraft III reaches a map through NVK, with approximately 12 FPS visible in the owner's photo. Performance still needs optimization, and PAL4 game audio remains unresolved. [Game results and photo](docs/gpu-vulkan/GAMES_20261127.md) |
| x64 application emulation / FEX ARM64EC | FEX is a possible x64 emulation path if Prism is unavailable. WinX baseline integration and game validation remain open. An x64 game needs a compatible loader and graphics DLL architecture. [FEX Windows guide](https://wiki.fex-emu.com/index.php/Development:ARM64EC#Windows) · [ARM64EC compatibility](https://learn.microsoft.com/en-us/windows/arm/arm64ec#interoperability) |
| Wi-Fi and Bluetooth | **Wi-Fi 0.5.8.0**, `oem5.inf`, Code 0 and full SYS hash were rechecked in the November 30 GPU acceptance. The user has reported occasional Wi-Fi loss; this inventory is not a sustained reconnect qualification. **Bluetooth 1.0.0.19** belongs to the earlier November inventory and was owner-confirmed working then. [Current Wi-Fi receipt](https://github.com/ruje0504-2/mesa-switch-woa/blob/d6672c8042911cfac4ce0465896e3093f73f5ab4/tegra-x1-wddm/docs/four-board-lite-20261130/permanent-permission.json) · [Driver history](https://github.com/ruje0504-2/Windows-for-Switch-Drivers/blob/hdh001-winarm-bounded-write/drivers/SwitchWifi/README.md) |
| Audio and backlight | **SwitchAudio 1.0.0.11**, `oem4.inf`, Code 0 and full SYS hash were rechecked in the November 30 GPU acceptance. Earlier tests confirmed speaker output and internal-panel brightness; this GPU run did not repeat those functional tests. [Current audio receipt](https://github.com/ruje0504-2/mesa-switch-woa/blob/d6672c8042911cfac4ce0465896e3093f73f5ab4/tegra-x1-wddm/docs/four-board-lite-20261130/permanent-permission.json) |
| RTC | **SwitchRtc 1.0.0.3** was installed in the November inventory. Earlier RTC/time restoration passed; that inventory is not a new long-duration retention test. |
| Fan and clocks | Fan 1.0.0.33 power tests covered ACTMON interrupts and the trained 204, 1331.2, 1600 and 2500 MHz memory rates. The later 1080p GPU baseline recorded Handheld mode, CPU DFLL active, fan mode 1 and zero EMC error. [Power tests](https://github.com/ruje0504-2/Windows-for-Switch-Drivers/blob/hdh001-winarm-bounded-write/docs/hdh001/dvfs-tray.md) · [1080p readback](https://github.com/ruje0504-2/mesa-switch-woa/blob/1cf6db16e13c34de39658641b68cdf71cabc292d/tegra-x1-wddm/docs/NVDEC_1080_D3D11VA_20261117.json) |
| Power button / S0 screen-off and wake | SwitchPowerButton 1.0.0.7 provides polling and core-voltage control. The earlier short-button wake result used 1.0.0.4. SC7 remains disabled. S4 remains unsupported. |
| Shutdown and restart | Earlier documented Lite battery package: **SwitchBattery 1.0.0.14**, including the request-ownership fix introduced in 1.0.0.8. The owner previously confirmed normal shutdown and native restart. BL31 r8 returns Windows Restart to the captured Windows entry; a cold boot after shutdown opens Hekate. [Power status](docs/hdh001-home/power-performance.md) |
| Charge termination and monitoring | The earlier documented SwitchBattery 1.0.0.14 retains charge termination, the safety timer and the 85% charge target. Pacecar shows battery net current and power. Both tray tools start at logon. A full charge and recharge cycle still awaits verification. [Power evidence](docs/hdh001-home/power-performance.md) |

The November 12–13 board inventory recorded Wi-Fi 0.5.7.0, touch 1.0.1.2 and SwitchSio 0.2.5.0. The default driver sources for touch and SwitchSio were 1.0.1.0 and 0.2.3.0 respectively. USB-C peripherals and headphones still await hardware testing. [Board porting status](docs/hdh001-home/PORTING.md)

WinX builds use the board-specific sources in `WindowsDrivers/t210/Icosa/` and `WindowsDrivers/t214/Hoag/`. To reproduce the companion Lite driver revision used with the November tests, see the [driver source and checkout instructions](WindowsDrivers/README.md#companion-lite-driver-revision). The GPU components have a separate [Mesa build and recovery record](https://github.com/ruje0504-2/mesa-switch-woa/blob/1cf6db16e13c34de39658641b68cdf71cabc292d/tegra-x1-wddm/docs/NVDEC_1080_D3D11VA_20261117.json). Driver licenses and provenance are recorded in [NOTICE.winx.md](NOTICE.winx.md).

## Storage profiles

Both **WINARM only** and **WINARM + FAT32** are supported build profiles.
The current card exposes FAT32 using `--expose-fat32`. The latest owner
comparison found no clear responsiveness difference between the two views;
earlier reports of stalls do not establish a confirmed cause or a completed
performance fix. Hekate uses the physical FAT32 partition in either profile.

Build BL33 and the Windows SD driver from the same generated header whenever
you change the view. [Storage build instructions](docs/hdh001-home/README.md#firmware-build)

## Building and installing

Start with the [Stage 6 guide](docs/hdh001-home/README.md) to prepare the boot files and drivers. Use your own Windows ARM64 image and a compatible Switchroot BL31. Windows driver packages and their hardware results are in the [companion driver repository](https://github.com/ruje0504-2/Windows-for-Switch-Drivers).

For an experimental multi-OS menu that can chainload Windows and boot other AArch64 Linux kernels with a matching Switch DTB, see the [ARM64 Linux/GRUB guide](docs/multiboot/arm64-linux-ja.md). `SWITCH_GRUB_MENU` optionally embeds the GRUB EFI binary; Linux kernel, DTB and initramfs remain distro/SKU-specific and have not been hardware-validated here.

See also the [EfiFs filesystem and OS capability matrix](docs/multiboot/efifs-os-capability-ja.md) and [iPadOS/XNU integration limits](docs/multiboot/ipados-xnu-ja.md). EfiFs provides filesystem access, not an OS kernel loader; WinX has no verified XNU loader or APFS boot path.

Preboot controls, screenshots, and WinX-only splash/wallpaper files are tracked in [UEFI input and screenshot support](docs/preboot-input-ja.md), [UEFI audio/network/Bluetooth status](docs/preboot-media-ja.md), and [WinX UEFI visual customization](docs/winx-visuals-ja.md).

The landscape UEFI selector, separate entries for multiple installs of one OS, and the read-only custom EFI manifest are described in [WinX multi-boot](docs/winx-multiboot-ja.md). The model-by-model UEFI/Windows driver gaps, GM20B gaming readiness and microSD speed/safety status are in the [driver gap audit](docs/driver-gap-audit-ja.md).

Source is grouped by Switch hardware code name (`Platforms/Switch/t210/Icosa/` and `Platforms/Switch/t214/{Iowa,Hoag,Aula}/`) and by OS (`OperatingSystems/{Windows,Linux,iPadOS,Other}`). The [board/source map](docs/switch-model-source-layout-ja.md) explains which profiles have tested hardware paths and which are identification/layout scaffolding only. Hoag-specific ACPI resources are split from common Windows devices; this source organization does not imply that Iowa/Aula peripherals or every OS driver are hardware-validated.

## Credits

Also referenced for this revision: [hayato41200/Windows-for-Switch-Drivers](https://github.com/hayato41200/Windows-for-Switch-Drivers), [steck0714/Windows-for-Switch-Drivers](https://github.com/steck0714/Windows-for-Switch-Drivers), [ruje0504-2/Winx](https://github.com/ruje0504-2/Winx), [ruje0504-2/mesa-switch-woa](https://github.com/ruje0504-2/mesa-switch-woa), [DanilKhmyrov/windows-switch](https://github.com/DanilKhmyrov/windows-switch) , [Tsunami714a](https://github.com/Tsunami714a) for the OLED adaptation/resources and contributed reports, and [brunostjohn/ios-on-switch-lmao](https://github.com/brunostjohn/ios-on-switch-lmao).

WinX builds on [NintendoSwitchPkg](https://github.com/steck0714/NintendoSwitchPkg) and [EDK II](https://github.com/tianocore/edk2), with the [Lumia950XLPkg](https://github.com/WOA-Project/Lumia950XLPkg) build workflow. Boot and board support draw on [Hekate](https://github.com/CTCaer/hekate), [Switchroot](https://switchroot.org/), [Switch-Linux device trees](https://github.com/shinyquagsire23/Switch-Linux), hayato41200’s [Windows-for-Switch firmware](https://github.com/hayato41200/Windows-for-Switch) and T210 driver snapshot, and the T214 Hoag driver snapshot from [ruje0504-2/Windows-for-Switch-Drivers](https://github.com/ruje0504-2/Windows-for-Switch-Drivers) at local source revision `ebdddd8`. The separately licensed GM20B diagnostic experiment retains its own notices.

Read-only filesystem EFI drivers come from [EfiFs v1.13](https://github.com/pbatard/efifs) (GPL-3.0-or-later; source pinned by the `efifs` submodule; see [filesystem driver notices](README.fsdrv)). The optional multi-OS EFI loader is built with [GNU GRUB](https://www.gnu.org/software/grub/); its GRUB modules and config are separate from EfiFs filesystem protocols.

iPadOS boot research references [ios-on-switch-lmao](https://github.com/brunostjohn/ios-on-switch-lmao) (GPL-2.0-only), [Apple XNU](https://github.com/apple-oss-distributions/xnu), Hekate and Switchroot. The WinX iPadOS notes use them as references and do not vendor that project's source or binaries. See the [iPadOS integration and per-model status](docs/multiboot/ipados-xnu-ja.md). For the original T210/Erista port, see the [upstream WinX notes](README.winx.md). [License](LICENSE)
