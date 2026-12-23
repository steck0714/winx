/* SPDX-License-Identifier: GPL-2.0-only */
#define Rd(b,o) MmioRead32((b)+(o))
#define Wr(b,o,v) MmioWrite32((b)+(o),(v))
#define Rm(b,o,c,s) MmioAndThenOr32((b)+(o),~(c),(s))
#define Us(t) gBS->Stall(t)
#define Log Print
STATIC BOOLEAN PexIsB01 (VOID) { return (MmioRead32(0x70000804)&0xfff0)==0x2120; }
STATIC BOOLEAN WaitBits (UINTN base,UINTN offset,UINT32 mask,UINT32 value,UINTN timeout)
{
  for(UINTN n=0;n<timeout;n+=10){if((Rd(base,offset)&mask)==value)return TRUE;Us(10);}
  return (Rd(base,offset)&mask)==value;
}
#include "../../Common/TegraUphy.h"
STATIC BOOLEAN B01UsbPrepareUphy (VOID)
{
  if (!PexIsB01() || (MmioRead32(CAR_BASE+0x50)>>28)!=5) return FALSE;
  // PLLE/UPHY are platform-shared. Do not gate a running PCIe/Wi-Fi clock
  // when USB init fails; the caller isolates only its host DMA/reset domain.
  if (!PlleEnable() || !UphyPreparePll(FALSE)) return FALSE;
  PlleHwSequence();
  return
         (MmioRead32(PX_PADCTL+PAD_UPHY_PLL_P0_1)&BIT15) &&
         (MmioRead32(CAR_BASE+PX_CAR_PLLE_MISC)&BIT11);
}
#undef Rd
#undef Wr
#undef Rm
#undef Us
#undef Log
