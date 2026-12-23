// SPDX-License-Identifier: BSD-2-Clause-Patent
// Read-only Nintendo Switch board identification for the Hekate -> BL33 path.
#ifndef WINX_SWITCH_BOARD_DETECT_H
#define WINX_SWITCH_BOARD_DETECT_H

#include <Uefi.h>
#include <Library/IoLib.h>
#include "SwitchBoardRegisters.h"

typedef enum {
  WinxSwitchBoardUnknown = 0,
  WinxSwitchBoardIcosa,
  WinxSwitchBoardIowa,
  WinxSwitchBoardHoag,
  WinxSwitchBoardAula
} WINX_SWITCH_BOARD;

typedef struct {
  WINX_SWITCH_BOARD Board;
  UINT32            HidRev;
  UINT32            Odm4;
  UINT8             ChipMajor;
  UINT8             BoardCode;
} WINX_SWITCH_BOARD_INFO;

// Use Hekate's cached register reads and the ODM4 hardware-type fields
// documented in Atmosphere's fuse_api.cpp. Unknown combinations have no
// retail profile, even when their chip revision matches a supported SoC.
STATIC inline
WINX_SWITCH_BOARD
WinxSwitchDecodeBoard (
  IN UINT32 HidRev,
  IN UINT32 Odm4
  )
{
  UINT32 Type = Odm4 & WINX_ODM4_TYPE_MASK;
  switch (HidRev & WINX_HIDREV_CHIP_MAJOR) {
    case WINX_HIDREV_T210:
      return Type == WINX_ODM4_ICOSA ? WinxSwitchBoardIcosa : WinxSwitchBoardUnknown;
    case WINX_HIDREV_T210B01:
      switch (Type) {
        case WINX_ODM4_IOWA: return WinxSwitchBoardIowa;
        case WINX_ODM4_HOAG: return WinxSwitchBoardHoag;
        case WINX_ODM4_AULA: return WinxSwitchBoardAula;
        default: break;
      }
      break;
    default: break;
  }
  return WinxSwitchBoardUnknown;
}

STATIC inline
WINX_SWITCH_BOARD_INFO
WinxSwitchDetectBoard (
  VOID
  )
{
  WINX_SWITCH_BOARD_INFO Info = { WinxSwitchBoardUnknown, 0, 0, 0, 0 };
#ifdef SWITCH_QEMU_TEST
  // The generic QEMU virt machine has no Tegra MMIO window. This opt-in
  // build switch exercises the menu without touching physical board registers.
  return Info;
#else
  Info.HidRev = MmioRead32 (WINX_APB_MISC_GP_HIDREV);
  Info.ChipMajor = (UINT8)((Info.HidRev >> 4) & 0x0F);

  if ((Info.HidRev & WINX_HIDREV_CHIP_MAJOR) != WINX_HIDREV_T210 &&
      (Info.HidRev & WINX_HIDREV_CHIP_MAJOR) != WINX_HIDREV_T210B01) {
    return Info;
  }

  Info.Odm4 = MmioRead32 (WINX_FUSE_ODM4_ADDRESS);
  Info.BoardCode = (UINT8)((Info.Odm4 >> 16) & 0x0F);
  Info.Board = WinxSwitchDecodeBoard (Info.HidRev, Info.Odm4);
  return Info;
#endif
}

typedef struct {
  CHAR8 *Product;
  CHAR8 *Sku;
} WINX_SWITCH_PRODUCT;

STATIC inline
CONST WINX_SWITCH_PRODUCT *
WinxSwitchProduct (
  IN WINX_SWITCH_BOARD Board
  )
{
  STATIC CONST WINX_SWITCH_PRODUCT Products[] = {
    [WinxSwitchBoardUnknown] = { "Nintendo Switch", "Unknown" },
    [WinxSwitchBoardIcosa]   = { "Nintendo Switch (HAC-001)", "HAC-001" },
    [WinxSwitchBoardIowa]    = { "Nintendo Switch (HAC-001-01)", "HAC-001-01" },
    [WinxSwitchBoardHoag]    = { "Nintendo Switch Lite (HDH-001)", "HDH-001" },
    [WinxSwitchBoardAula]    = { "Nintendo Switch OLED (HEG-001)", "HEG-001" }
  };
  return &Products[(UINTN)Board < ARRAY_SIZE (Products) ? Board : WinxSwitchBoardUnknown];
}

STATIC inline
CONST CHAR16 *
WinxSwitchBoardName (
  IN WINX_SWITCH_BOARD Board
  )
{
  switch (Board) {
    case WinxSwitchBoardIcosa: return L"Icosa / Erista / HAC-001";
    case WinxSwitchBoardIowa:  return L"Iowa / Mariko / HAC-001-01";
    case WinxSwitchBoardHoag:  return L"Hoag / Switch Lite / HDH-001";
    case WinxSwitchBoardAula:  return L"Aula / OLED / HEG-001";
    default:                  return L"Unknown Switch board";
  }
}

STATIC inline
BOOLEAN
WinxSwitchBuildHasPinnedBoard (
  VOID
  )
{
#if defined(SWITCH_BOARD_ICOSA) || defined(SWITCH_BOARD_ERISTA) || \
    defined(SWITCH_BOARD_IOWA)  || defined(SWITCH_BOARD_MARIKO) || \
    defined(SWITCH_BOARD_HOAG)  || defined(SWITCH_BOARD_LITE) || \
    defined(SWITCH_LITE_TOUCH)  || defined(SWITCH_BOARD_AULA) || \
    defined(SWITCH_BOARD_OLED)
  return TRUE;
#else
  return FALSE;
#endif
}

STATIC inline
BOOLEAN
WinxSwitchBuildMatchesBoard (
  IN WINX_SWITCH_BOARD Board
  )
{
#if defined(SWITCH_BOARD_ICOSA) || defined(SWITCH_BOARD_ERISTA)
  return (BOOLEAN)(Board == WinxSwitchBoardIcosa);
#elif defined(SWITCH_BOARD_IOWA) || defined(SWITCH_BOARD_MARIKO)
  return (BOOLEAN)(Board == WinxSwitchBoardIowa);
#elif defined(SWITCH_BOARD_HOAG) || defined(SWITCH_BOARD_LITE) || defined(SWITCH_LITE_TOUCH)
  return (BOOLEAN)(Board == WinxSwitchBoardHoag);
#elif defined(SWITCH_BOARD_AULA) || defined(SWITCH_BOARD_OLED)
  return (BOOLEAN)(Board == WinxSwitchBoardAula);
#else
  (VOID)Board;
  return TRUE;
#endif
}

#endif
