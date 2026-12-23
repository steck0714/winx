# Four-board source integration — November 30, 2026 (Pacific)

The published branch includes the 23 implementation commits from the prior
`9afef0e` source through `e8e732390934b5baefc072fc9ba0547b24fd9d8d`.
The separate README correction `4d0583f` is retained. This publication integrates
existing prepared source; no new build, test or device operation was performed
for it, as requested by the owner.

## Included paths

- Reliable retail identity from HIDREV/ODM4, SMBIOS selection, matching board
  gates and explicit Windows GPU resource profiles.
- Preferred SwitchFan + SPB: shared claim/release, original-state restoration,
  failure retention and restart; Icosa MAX77621/GPIO6 and distinct B01 board
  branches, including DP pad-power ownership and OS critical thermal shutdown.
- Separate Iowa/Aula SwitchBattery and SwitchAudio ACPI/INF bindings; common
  charging and runtime calibration checks, BM92 USB-C/dock negotiation,
  XUSB/UPHY/GPIO/IRQ resources, audio DMA/power teardown and failure handling.
- Optional Icosa/Iowa internal display, shared dock handoff, Aula DSI resource
  contract for the companion KMD brightness path, and detachable UART/GPIO
  Joy-Con input with the UART-B debug table excluded.
- Existing Lite entry points, separate SIO path, accepted Audio11/Battery15
  behavior carried into shared candidates, and no automatic firmware deployment.

## Source package versions

These are current INF identifiers. They do not claim that the corresponding
new SYS or firmware is installed or accepted on any model.

| Package | INF DriverVer | Source |
| --- | --- | --- |
| Icosa SwitchFan | `11/30/2026,1.0.0.5` | [`switchfan.inf`](../WindowsDrivers/t210/Icosa/drivers/SwitchFan/switchfan.inf) |
| Iowa/Aula SwitchFan | `11/30/2026,1.0.0.3` | [`switchb01fan.inf`](../WindowsDrivers/t214/Common/drivers/SwitchFan/switchb01fan.inf) |
| Icosa/Hoag SwitchBattery | `11/30/2026,1.0.0.17` | [`switchbattery.inf`](../WindowsDrivers/t214/Hoag/drivers/SwitchBattery/switchbattery.inf) |
| Iowa/Aula SwitchBattery | `11/30/2026,1.0.0.3` | [`switchb01battery.inf`](../WindowsDrivers/t214/Common/drivers/SwitchBattery/switchb01battery.inf) |
| Hoag SwitchAudio | `11/29/2026,1.0.0.11` | [`switchaudio.inf`](../WindowsDrivers/t214/Hoag/drivers/SwitchAudio/switchaudio.inf) |
| Iowa/Aula SwitchAudio | `11/30/2026,1.0.0.1` | [`switchb01audio.inf`](../WindowsDrivers/t214/Common/drivers/SwitchAudio/switchb01audio.inf) |
| Detachable Joy-Con | `11/30/2026,0.1.0.0` | [`switchjoycon.inf`](../WindowsDrivers/Common/SwitchJoyCon/switchjoycon.inf) |

The Lite GPU acceptance on boot131085 retained installed Audio `1.0.0.11`
(full SHA-256 `b551af151149d3e8c40ae9445ddb5ceb5ce505bfd5cc46e41daa906220cb7c7a`)
and Wi-Fi `0.5.8.0`
(`332273de65d52202bd7af3b7f99f2dea96a056db706858763a7f1af948c5c7b2`).
Its firmware and board-provider combination was not replaced by this source
publication. The candidate Battery `1.0.0.17` above is not an installed-baseline
claim. [Exact accepted receipt](https://github.com/ruje0504-2/mesa-switch-woa/blob/d6672c8042911cfac4ce0465896e3093f73f5ab4/tegra-x1-wddm/docs/four-board-lite-20261130/permanent-permission.json).

## Existing verification and remaining software work

Earlier board-detection, compiled AML, provider ownership/restore, battery,
charging, USB/dock, audio, firmware and ARM64 driver builds/models were
recorded during preparation. The final frozen driver target receipt predates
`e8e7323` and binds `ea988cc5`; its successful build must not be described as a
build of the subsequent teardown fixes. No fresh build/test was requested for
this publication.

DeepSeek independently reviewed an earlier freeze and later clarified the
findings. Confirmed GPIO-echo and failed-power-teardown repairs are included in
`e8e7323`. The following software items remain explicit follow-up work:

- Bind each detachable Joy-Con UART interrupt to its raw/translated resource
  in PrepareHardware, rather than relying on static interrupt creation order.
- Specify and implement the applicable S0 device-wake policy for the B01 PD
  path; a wake-capable interrupt alone does not establish S0 idle or Sx wake.
- Rebuild the drivers affected by the last teardown changes and finish review
  of those final differences. Earlier model/target results remain scoped to
  their original source and binaries.

Each newly prepared firmware/peripheral combination still requires actual
board startup, failures/rollback, cleanup and power-transition checks. Icosa,
Iowa and Aula require their corresponding hardware. USB/dock protocol models
do not prove external pixels, USB enumeration or audio. SC7/S4 and general
system wake are not newly supported by this source integration.

The preferred SwitchFan route and retained SwBatt alternative have mutually
exclusive bus/endpoint owners; do not install competing providers together.
The overlap of Icosa/Hoag `SWOA0401` fan packages requires an explicit selected
provider and installed-file hash check.

## Source attribution

Board mechanisms were traced to Switchroot
[`cf785c4c176499b301170d79fe57b77f365b73cd`](https://github.com/CTCaer/switch-l4t-platform-t210-nx/tree/cf785c4c176499b301170d79fe57b77f365b73cd)
and Hekate
[`8e1392df4569ac501a115867056b13c361429e9e`](https://github.com/CTCaer/hekate/tree/8e1392df4569ac501a115867056b13c361429e9e),
with existing WinX implementations reused. [Tsunami714a](https://github.com/Tsunami714a)
provided OLED adaptation/resources and dated bring-up reports; their reports
of GPU DWM, FL11_0 and Clear readback, and the later smooth desktop after the
`step.log` repair, are contributor evidence for their own component combination.
The `step.log` overhead came from the contributor's local bring-up probe in
their Mesa KMD. It is not a general upstream OLED or WinX compatibility defect
and does not require importing that probe or its logging fix. The proposed
[windows-switch PR #2](https://github.com/DanilKhmyrov/windows-switch/pull/2)
was withdrawn for this reason; no replacement logging PR is being submitted.
