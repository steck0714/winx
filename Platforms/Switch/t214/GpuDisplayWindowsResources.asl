// Hekate initializes the board's DSI panel. SimpleFbDxe publishes its reserved
// 720x1280 native POST buffer; the Windows display KMD validates the live DC
// timings, pitch/address and acquired POST ownership before taking it over.
// Tegra210 / Tegra210B01 share Display A and SPI 73 (GSI 105).
                Memory32Fixed (ReadWrite, 0xF5A00000, 0x00384000)
                Memory32Fixed (ReadWrite, 0x54200000, 0x00004000)
