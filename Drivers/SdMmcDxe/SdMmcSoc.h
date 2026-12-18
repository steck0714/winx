/** @file
  SoC-dependent SDMMC1 parameters (Tegra210 "Erista" vs Tegra210B01 "Mariko": Lite, OLED, v2).

  Values follow CTCaer/hekate bdk/storage/sdmmc_driver.c for SDMMC1 at 3.3 V:
    - tap value      : tap_values_t210[SDMMC_1] = 4        | T210B01: 11
    - trim value     : trim_values_t210[SDMMC_1] = 2       | T210B01: 14
    - VREF_SEL       : 7 (T210)                            | T210B01: 0
    - autocal offset : pd = -3 (0x7D), pu = 0              | T210B01: 0 / 0
    - fallback pad   : up 12, down 12 (0xC0C)              | T210B01: 8 / 8 (0x808)
    - CLK pull-down, no Schmitt inputs (T210)              | T210B01: no pull, Schmitt on all six pins
    - pad slew codes 0x5 in PADCTRL[31:28] after LDO2 on   | T210B01: not needed
    - periodic_calibration = 1 (autocal on every card clock enable) | T210B01: 0
  Kept free of any MMIO so it can be unit-tested on the host (Tools/host-tests/sdmmc-soc).
**/
#ifndef SD_MMC_SOC_H_
#define SD_MMC_SOC_H_

typedef struct {
  BOOLEAN  IsB01;
  BOOLEAN  PeriodicCal;     // T210 only: re-run pad auto calibration every time the card clock is enabled
  UINT8    Tap;
  UINT8    Trim;
  UINT8    VrefSel;
  UINT32   AutocalOff;      // value ORed into AUTOCALCFG after clearing the 0x7F7F offset fields: (pd << 8) | pu
  UINT32   FallbackPad;     // PADCTRL[23:12] used when auto calibration times out
} SD_SOC_CFG;

/**
  Decode APB_MISC_GP_HIDREV (0x70000804): [15:8] chip id (0x21 = Tegra210 family), [7:4] major revision
  (1 = T210 / Erista, 2 and up = T210B01, the same rule hekate's hw_get_chip_id() uses).

  @retval TRUE   Supported; *Cfg is filled in.
  @retval FALSE  Not a Tegra210 family SoC.
**/
STATIC
BOOLEAN
SdSocConfigFromHidRev (
  IN  UINT32      HidRev,
  OUT SD_SOC_CFG  *Cfg
  )
{
  UINT32  Major;

  if (((HidRev >> 8) & 0xFF) != 0x21) {
    return FALSE;
  }

  Major = (HidRev >> 4) & 0xF;
  if (Major == 0) {
    return FALSE;
  }

  if (Major >= 2) {
    Cfg->IsB01       = TRUE;
    Cfg->PeriodicCal = FALSE;
    Cfg->Tap         = 11;
    Cfg->Trim        = 14;
    Cfg->VrefSel     = 0;
    Cfg->AutocalOff  = 0;
    Cfg->FallbackPad = 0x808;
  } else {
    Cfg->IsB01       = FALSE;
    Cfg->PeriodicCal = TRUE;
    Cfg->Tap         = 4;
    Cfg->Trim        = 2;
    Cfg->VrefSel     = 7;
    Cfg->AutocalOff  = (0x7DU << 8);
    Cfg->FallbackPad = 0xC0C;
  }

  return TRUE;
}

#endif
