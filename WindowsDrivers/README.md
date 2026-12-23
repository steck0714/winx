# Windows drivers by Tegra and board

Windows driver code and packages are kept under the Switch SoC and board code name. Status labels distinguish physical reports from source-only work.

| SoC / board | Directory | Current coverage |
|---|---|---|
| T210 / Icosa / Erista | [`t210/Icosa`](t210/Icosa/README.md) | MAX77621/MAX77620 GPIO6 SPB power backend, shared battery source and opt-in display/USB/rail preparation; matching hardware validation remains pending. |
| T214 / Hoag / Switch Lite | [`t214/Hoag`](t214/Hoag/README.md) | Existing Lite hardware results remain revision-specific. Integrated driver candidates do not replace the installed baseline automatically. |
| T214 / Iowa and Aula | [`t214/Common/drivers`](t214/Common/drivers) | Shared B01 SwitchFan, SwitchBattery and SwitchAudio implementations with distinct Iowa/Aula ACPI IDs, board selection and SPB resources. Both boards require their own runtime validation. |
| Detachable Joy-Con rails | [`Common/SwitchJoyCon`](Common/SwitchJoyCon/README.md) | Common UART/GPIO input implementation for Icosa/Iowa/Aula. Explicit IRQ resource binding is still pending; Lite retains its own SIO path. |

The Windows Wi-Fi packet core is shared from [`t214/Hoag/drivers/SwitchWifi`](t214/Hoag/drivers/SwitchWifi/README.md). The T210 package keeps its ACPI ID and board-specific preparation separate. It does not include Broadcom firmware or calibration data; those must come from the matching board installation.

Related reference code comes from [CTCaer Switch L4T](https://github.com/CTCaer/switch-l4t-kernel-4.9), including its Linux BCM4356 and Tegra PCIe paths. Linux support is design evidence, not proof that the Windows driver works.

## Companion Lite driver revision

The Lite firmware branch paired its November power and performance work with board-driver commit `06614ee6b9bbe80682f3f45e2c84a5cdd9f69133`. This revision includes the Fan 1.0.0.33 ACTMON implementation and the desktop power tools. The board sources are in `t210/Icosa/`, `t214/Hoag/`, shared `t214/Common/drivers/` and `Common/`; select the actual board profile. [Pinned companion source](https://github.com/ruje0504-2/Windows-for-Switch-Drivers/tree/06614ee6b9bbe80682f3f45e2c84a5cdd9f69133) · [Tested power configuration](../docs/hdh001-home/power-performance.md)

To check out that exact revision alongside the vendored sources, run the following command from the WinX repository root.

```sh
git submodule update --init --checkout -- WindowsDrivers/t214/Hoag-companion
```

## Candidate package versions

See the [four-board integration record](../docs/four-board-source-20261130.md)
for versions read from the current INF files. These source/package identifiers
are separate from the versions and exact binary hashes accepted on a device.
The existing Fan `SWOA0401` matches overlap across the Icosa and Hoag packages;
select one correct provider and check its installed hash before deployment.
