/* SPDX-License-Identifier: GPL-2.0-only
 * Shared PLLE/UPHY calibration from WifiPcie.h and pinned Switchroot.
 * The caller supplies Rd/Wr/Rm/Us/Log/WaitBits/PexIsB01. Lane muxing stays
 * with its PCIe or USB owner; USB must never configure PCIe lane 0.
 */
#ifndef WINX_TEGRA_UPHY_H
#define WINX_TEGRA_UPHY_H
#define PX_CAR_PLLE_BASE    0x0E8
#define PX_CAR_PLLE_MISC    0x0EC
#define PX_CAR_PLLE_SS      0x068
#define PX_CAR_PLLE_AUX     0x48C
#define PX_CAR_XUSBIO_PLL   0x51C
#define PX_CAR_OSC_CTRL     0x050
#define PX_CAR_RST_W        0x35C
#define PX_CAR_ENB_W        0x364
#define PX_CAR_RST_W_SET    0x438
#define PX_CAR_RST_W_CLR    0x43C
#define PX_CAR_ENB_W_SET    0x448
#define PX_CAR_RST_Y_CLR    0x2AC
#define PX_W_PADCTL         BIT14               // reset 142
#define PX_W_XUSB           BIT15               // clk/reset 143 (xusb gate)
#define PX_Y_UPHY           BIT13               // reset 205 PEX_USB_UPHY
#define PX_PADCTL           0x7009F000
#define PAD_USB3_PAD_MUX    0x028
#define PAD_UPHY_PLL_P0_1   0x360
#define PAD_UPHY_PLL_P0_2   0x364
#define PAD_UPHY_PLL_P0_4   0x36C
#define PAD_UPHY_PLL_P0_5   0x370
#define PAD_UPHY_PLL_P0_8   0x37C
#include "../WifiBtApp/t214/uphy.h"

STATIC
BOOLEAN
PlleEnable (
  VOID
  )
{
  UINT32  V;

  if (Rd (CAR_BASE, PX_CAR_PLLE_AUX) & BIT24) {
    Log (L"plle: HW sequencer already running (AUX=%08x)", Rd (CAR_BASE, PX_CAR_PLLE_AUX));
    return TRUE;
  }
  if (Rd (CAR_BASE, PX_CAR_PLLE_BASE) & BIT31) {
    Log (L"plle: already enabled (BASE=%08x MISC=%08x)", Rd (CAR_BASE, PX_CAR_PLLE_BASE), Rd (CAR_BASE, PX_CAR_PLLE_MISC));
    return TRUE;
  }
  Log (L"plle: enabling from OSC_CTRL=%08x (table assumes 38.4 MHz pll_ref: M=2 N=125 CML=14)", Rd (CAR_BASE, PX_CAR_OSC_CTRL));
  Rm (CAR_BASE, PX_CAR_PLLE_BASE, BIT30, 0);                                   // no lock override
  V = Rd (CAR_BASE, PX_CAR_PLLE_MISC);
  V |= BIT9 | BIT14 | BIT8;                                                    // LOCK_ENABLE | IDDQ_SW_CTRL | PLLE_PTS
  V &= ~(BIT13 | (3U << 4) | (2U << 2));                                       // IDDQ_SW_VALUE, VREG_BG_CTRL, VREG_CTRL
  Wr (CAR_BASE, PX_CAR_PLLE_MISC, V);
  Us (5);
  Rm (CAR_BASE, PX_CAR_PLLE_SS, 0, BIT10 | BIT11 | BIT12);                     // SS disabled while locking
  Rm (CAR_BASE, PX_CAR_PLLE_BASE, 0xFF | (0xFFU << 8) | (0x1FU << 24), 2 | (125U << 8) | (14U << 24));
  Us (1);
  Rm (CAR_BASE, PX_CAR_PLLE_BASE, 0, BIT31);                                   // enable
  if (!WaitBits (CAR_BASE, PX_CAR_PLLE_MISC, BIT11, BIT11, 20000)) {
    Log (L"plle: NO LOCK (BASE=%08x MISC=%08x)", Rd (CAR_BASE, PX_CAR_PLLE_BASE), Rd (CAR_BASE, PX_CAR_PLLE_MISC));
    return FALSE;
  }
  V = Rd (CAR_BASE, PX_CAR_PLLE_SS);
  V &= ~(BIT14 | BIT15 | 0x1FF | (0xFFU << 16) | (0x3FU << 24));
  // Switchroot clk-tegra210b01.c supplies distinct PLLE spread coefficients.
  V |= PexIsB01 () ? (0x25U | (1U << 16) | (0x20U << 24)) :
                    (0x21U | (1U << 16) | (0x23U << 24));
  Wr (CAR_BASE, PX_CAR_PLLE_SS, V);
  V &= ~(BIT12 | BIT10);
  Wr (CAR_BASE, PX_CAR_PLLE_SS, V);
  Us (1);
  V &= ~BIT11;
  Wr (CAR_BASE, PX_CAR_PLLE_SS, V);
  Us (1);
  Log (L"plle: locked, BASE=%08x MISC=%08x SS=%08x", Rd (CAR_BASE, PX_CAR_PLLE_BASE), Rd (CAR_BASE, PX_CAR_PLLE_MISC), Rd (CAR_BASE, PX_CAR_PLLE_SS));
  return TRUE;
}

STATIC
VOID
PlleHwSequence (
  VOID
  )
{
  UINT32  V;

  if (Rd (CAR_BASE, PX_CAR_PLLE_AUX) & BIT24) {
    return;
  }
  if (!(Rd (CAR_BASE, PX_CAR_PLLE_MISC) & BIT11)) {
    Log (L"plle: hw sequence skipped, PLLE not locked");
    return;
  }
  Rm (CAR_BASE, PX_CAR_PLLE_MISC, BIT14, 0);                                   // IDDQ_SW_CTRL off
  V = Rd (CAR_BASE, PX_CAR_PLLE_AUX);
  V |= BIT3 | BIT31;                                                           // USE_LOCKDET | SS_SEQ_INCLUDE
  V &= ~(BIT4 | BIT6);                                                         // ENABLE_SWCTL | SS_SWCTL
  Wr (CAR_BASE, PX_CAR_PLLE_AUX, V);
  Us (1);
  V |= BIT24;                                                                  // SEQ_ENABLE
  Wr (CAR_BASE, PX_CAR_PLLE_AUX, V);
  Us (1);
  Log (L"plle: HW sequencer started, AUX=%08x", Rd (CAR_BASE, PX_CAR_PLLE_AUX));
}

// ---------------------------------------------------------------------------------------------
// XUSB padctl access + UPHY PLL  (tegra210_pex_uphy_enable)
// ---------------------------------------------------------------------------------------------
STATIC
BOOLEAN
PadctlUp (
  VOID
  )
{
  if ((Rd (CAR_BASE, PX_CAR_ENB_W) & PX_W_XUSB) != 0 && (Rd (CAR_BASE, PX_CAR_RST_W) & (PX_W_XUSB | PX_W_PADCTL)) == 0) {
    return TRUE;
  }
  Log (L"padctl: enabling clock + releasing reset (xusb gate id143, padctl reset id142)");
  Wr (CAR_BASE, PX_CAR_ENB_W_SET, PX_W_XUSB);
  Wr (CAR_BASE, PX_CAR_RST_W_SET, PX_W_XUSB);
  Us (2);
  Wr (CAR_BASE, PX_CAR_RST_W_CLR, PX_W_XUSB);
  Wr (CAR_BASE, PX_CAR_RST_W_CLR, PX_W_PADCTL);
  Us (2);
  return (Rd (CAR_BASE, PX_CAR_RST_W) & (PX_W_XUSB | PX_W_PADCTL)) == 0;
}

STATIC
BOOLEAN
UphyWait (
  IN UINTN        Off,
  IN UINT32       Mask,
  IN UINT32       Val,
  IN CONST CHAR16 *What
  )
{
  if (!WaitBits (PX_PADCTL, Off, Mask, Val, 100000)) {
    Log (L"uphy: TIMEOUT waiting for %s (reg %03x = %08x)", What, Off, Rd (PX_PADCTL, Off));
    return FALSE;
  }
  return TRUE;
}

STATIC
BOOLEAN
UphyPreparePll (
  IN BOOLEAN ConfigurePcieLane0
  )
{
  if (!PadctlUp ()) {
    Log (L"uphy: padctl not accessible");
    return FALSE;
  }
  if (PexIsB01 () && !T214UphyManagementEnable ()) {
    Log (L"uphy: B01 management clock did not enable");
    return FALSE;
  }
  Log (L"uphy: PLL_P0 CTL1=%08x CTL2=%08x CTL4=%08x CTL5=%08x CTL8=%08x PAD_MUX=%08x XUSBIO=%08x",
       Rd (PX_PADCTL, PAD_UPHY_PLL_P0_1), Rd (PX_PADCTL, PAD_UPHY_PLL_P0_2), Rd (PX_PADCTL, PAD_UPHY_PLL_P0_4),
       Rd (PX_PADCTL, PAD_UPHY_PLL_P0_5), Rd (PX_PADCTL, PAD_UPHY_PLL_P0_8), Rd (PX_PADCTL, PAD_USB3_PAD_MUX), Rd (CAR_BASE, PX_CAR_XUSBIO_PLL));

  if (Rd (CAR_BASE, PX_CAR_XUSBIO_PLL) & BIT24) {
    Log (L"uphy: XUSBIO PLL HW sequencer already running, skipping PLL calibration");
  } else {
    Wr (CAR_BASE, PX_CAR_RST_Y_CLR, PX_Y_UPHY);                                  // release PEX_USB_UPHY reset (id 205)
    Us (10);
    if (PexIsB01 ()) {
      // Only lane 0 belongs to this Wi-Fi path; leave USB lane defaults alone.
      if (ConfigurePcieLane0) T214PcieLaneDefaults (0);
      T214UphyPllDefaults ();
    } else {
      Rm (PX_PADCTL, PAD_UPHY_PLL_P0_2, 0xFFFFFFU << 4, 0x136U << 4);            // CAL_CTRL
      Rm (PX_PADCTL, PAD_UPHY_PLL_P0_5, 0xFFU << 16, 0x2AU << 16);               // DCO_CTRL
    }
    Rm (PX_PADCTL, PAD_UPHY_PLL_P0_1, 0, BIT4);                                  // PWR_OVRD
    Rm (PX_PADCTL, PAD_UPHY_PLL_P0_2, 0, BIT2);                                  // CAL_OVRD
    Rm (PX_PADCTL, PAD_UPHY_PLL_P0_8, 0, BIT15);                                 // RCAL_OVRD
    Rm (PX_PADCTL, PAD_UPHY_PLL_P0_4, (3U << 12) | (0xFU << 4), (2U << 12) | BIT15);   // TXCLKREF_SEL=USB, TXCLKREF_EN, REFCLK_SEL=0
    Rm (PX_PADCTL, PAD_UPHY_PLL_P0_1, (3U << 16) | (0xFFU << 20), 0x19U << 20);  // FREQ_MDIV=0, FREQ_NDIV=0x19
    Rm (PX_PADCTL, PAD_UPHY_PLL_P0_1, BIT0, 0);                                  // IDDQ off
    Rm (PX_PADCTL, PAD_UPHY_PLL_P0_1, 3U << 1, 0);                               // SLEEP = 0
    Us (20);
    Rm (PX_PADCTL, PAD_UPHY_PLL_P0_4, 0, BIT8);                                  // REFCLKBUF_EN
    Rm (PX_PADCTL, PAD_UPHY_PLL_P0_2, 0, BIT0);                                  // CAL_EN
    if (!UphyWait (PAD_UPHY_PLL_P0_2, BIT1, BIT1, L"CAL_DONE")) {
      return FALSE;
    }
    Rm (PX_PADCTL, PAD_UPHY_PLL_P0_2, BIT0, 0);
    if (!UphyWait (PAD_UPHY_PLL_P0_2, BIT1, 0, L"CAL_DONE clear")) {
      return FALSE;
    }
    Rm (PX_PADCTL, PAD_UPHY_PLL_P0_1, 0, BIT3);                                  // ENABLE
    if (!UphyWait (PAD_UPHY_PLL_P0_1, BIT15, BIT15, L"PLL LOCKDET")) {
      return FALSE;
    }
    Rm (PX_PADCTL, PAD_UPHY_PLL_P0_8, 0, BIT12 | BIT13);                         // RCAL_EN | RCAL_CLK_EN
    if (!UphyWait (PAD_UPHY_PLL_P0_8, BIT31, BIT31, L"RCAL_DONE")) {
      return FALSE;
    }
    Rm (PX_PADCTL, PAD_UPHY_PLL_P0_8, BIT12, 0);
    if (!UphyWait (PAD_UPHY_PLL_P0_8, BIT31, 0, L"RCAL_DONE clear")) {
      return FALSE;
    }
    Rm (PX_PADCTL, PAD_UPHY_PLL_P0_8, BIT13, 0);
    // tegra210_xusb_pll_hw_control_enable()
    Rm (CAR_BASE, PX_CAR_XUSBIO_PLL, BIT2 | BIT0, BIT6 | BIT13);                 // clear CLK_ENABLE_SWCTL|PADPLL_RESET_SWCTL, set USE_LOCKDET|SLEEP_IDDQ
    Rm (PX_PADCTL, PAD_UPHY_PLL_P0_1, BIT4, 0);
    Rm (PX_PADCTL, PAD_UPHY_PLL_P0_2, BIT2, 0);
    Rm (PX_PADCTL, PAD_UPHY_PLL_P0_8, BIT15, 0);
    Us (20);
    Rm (CAR_BASE, PX_CAR_XUSBIO_PLL, 0, BIT24);                                  // tegra210_xusb_pll_hw_sequence_start()
    Log (L"uphy: PLL calibrated + locked, XUSBIO=%08x CTL1=%08x", Rd (CAR_BASE, PX_CAR_XUSBIO_PLL), Rd (PX_PADCTL, PAD_UPHY_PLL_P0_1));
  }

  return TRUE;
}

#endif
