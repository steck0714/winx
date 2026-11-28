# GM20B graphics on Switch Lite

The Windows ARM64 WDDM driver and Mesa NVK port for HDH-001 (T214) are maintained on the companion project's `tgd3d-vulkan` branch. The standard WinX Lite profile uses Microsoft Basic Display. [Current hardware status](https://github.com/ruje0504-2/mesa-switch-woa/blob/tgd3d-vulkan/tegra-x1-wddm/docs/STATUS.md) · [WinX integration guide](https://github.com/ruje0504-2/mesa-switch-woa/blob/tgd3d-vulkan/tegra-x1-wddm/docs/PORTING.md)

## Results on the tested Lite

The owner verified DWM window interaction and a five-minute native ARM64 Vulkan `vkcube` run with the fixed-landscape companion stack. PAL4 later reached a game scene, and Warcraft III reached a map. The Warcraft III photograph shows approximately 12 FPS at the captured moment. Game performance and PAL4 audio remain open. [Vulkan window test](https://github.com/ruje0504-2/mesa-switch-woa/blob/1cf6db16e13c34de39658641b68cdf71cabc292d/tegra-x1-wddm/docs/VKCUBE_ACCEPTANCE_20261116.md) · [Game results, photo and PAL4 follow-up](GAMES_20261127.md)

## Earlier off-screen results

The `vulkan-test` branch recorded these hardware observations before the desktop and game runs. At that stage, general command and residency validation, per-engine reset and resubmission were still open.

| Build | Reported result | What it does not establish |
| --- | --- | --- |
| .87 | A one-boot KMD accepted NVK packets of 7,500, 148, and 1,556 bytes. Draw fence 27 completed; recovery status was 0. Readback matched 300 red pixels, 724 blue pixels, and 128 guard bytes. | WinX integration, Windows DWM, display presentation, or other Switch models. |
| .59 / ABI 31 | Ordered page-table updates, TLB flush, fill/copy and draw diagnostics completed; both 4,000-byte regions and all 48 guard words matched. | A Vulkan API draw, live VidMm, or a general-purpose graphics driver. |


## Verification scope

These physical results apply to the cited Lite hardware and driver builds. Other Switch models require their own clock, power, interrupt, memory and display validation. The WinX iPadOS work remains at the design and documentation stage. [Verification guide](../verification-status.md) · [Switch GPU SKU matrix](SKU-PORTING.md)

## References

- [Pinned Mesa/NVK](https://github.com/danfromtico/mesa-switch/tree/0ff52079ca9e9e837ed27eb95a8d239f439a1864/src/nouveau/vulkan/nvkmd)
- [Switchroot nvgpu](https://github.com/CTCaer/switch-l4t-kernel-nvgpu/tree/1ae0167d360287ca78f5a2572f0de42594140312/drivers/gpu/nvgpu)
- [Linux Nouveau v6.12](https://github.com/torvalds/linux/tree/v6.12/drivers/gpu/drm/nouveau/nvkm)
- [Microsoft render-only WDDM sample](https://github.com/microsoft/graphics-driver-samples/tree/de4a2161991eda254013da6c18226f5ea06e4a9c/render-only-sample/roskmd)
- [deko3d queue synchronization](https://github.com/devkitPro/deko3d/blob/373bfd43d8b2d805fa2eb7d406dbb823032df958/source/dk_queue.cpp)
