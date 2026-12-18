// Host test: SoC detection / parameter choice for SdMmcDxe (Erista vs T210B01). No MMIO involved.
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
typedef uint8_t UINT8; typedef uint32_t UINT32; typedef int BOOLEAN;
#define TRUE 1
#define FALSE 0
#define STATIC static
#define IN
#define OUT
#include "../../../Drivers/SdMmcDxe/SdMmcSoc.h"

static void Check (UINT32 Hid, int Supported, int B01, int Tap, int Trim, int Vref, UINT32 Off, UINT32 Fb)
{
  SD_SOC_CFG C = {0};
  int Ok = SdSocConfigFromHidRev (Hid, &C);
  printf ("HIDREV %08x -> %s%s\n", Hid, Ok ? (C.IsB01 ? "T210B01" : "T210/Erista") : "unsupported", "");
  assert (Ok == Supported);
  if (!Ok) return;
  assert (C.IsB01 == B01 && C.Tap == Tap && C.Trim == Trim && C.VrefSel == Vref && C.AutocalOff == Off && C.FallbackPad == Fb && C.PeriodicCal == !B01);   // periodic calibration is T210-only
}

int main (void)
{
  // Erista (HAC-001): chip 0x21, major 1.  This used to hit "return EFI_UNSUPPORTED" (=> no BlockIo => empty `map`).
  Check (0x00002111, 1, 0, 4, 2, 7, 0x7D00, 0xC0C);
  Check (0x00002110, 1, 0, 4, 2, 7, 0x7D00, 0xC0C);
  // Lite / OLED / v2 (T210B01): unchanged from before.
  Check (0x00002120, 1, 1, 11, 14, 0, 0, 0x808);
  Check (0x00002121, 1, 1, 11, 14, 0, 0, 0x808);
  Check (0xAB002122, 1, 1, 11, 14, 0, 0, 0x808);   // upper bits are ignored
  // Anything that is not Tegra210 family stays unsupported.
  Check (0x00001210, 0, 0, 0, 0, 0, 0, 0);
  Check (0x00002100, 0, 0, 0, 0, 0, 0, 0);          // major 0
  Check (0x00000000, 0, 0, 0, 0, 0, 0, 0);
  // The old gate, for the record: only 0x2120 passed.
  assert (((0x2110u) & 0xFFF0) != 0x2120);
  puts ("sdmmc soc host test OK");
  return 0;
}
