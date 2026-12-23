// SPDX-License-Identifier: BSD-2-Clause-Patent
// Switchroot cf785c4 Odin/Fric/Modin pinmux: PCC1 = DP, no pull, tristate,
// input enabled, 1.8V. Hoag/Vali leaves it disabled. Firmware configures the
// unowned SFIO pin before Windows starts; KMD only verifies this handoff.
#include "../../Platforms/Switch/SwitchBoardDetect.h"
#define WINX_DP_HPD_PAD 0x7000319cU
#define WINX_DP_HPD_MASK 0x45fU
#define WINX_DP_HPD_VALUE 0x50U
#define WINX_DP_HPD_CNF 0x6000d700U
#define WINX_DP_HPD_OE 0x6000d710U
STATIC EFI_STATUS WinxDockPrepareHpd (VOID)
{
  WINX_SWITCH_BOARD Board = WinxSwitchDetectBoard ().Board;
  UINT32 Pin, Cnf, Oe;
  if (!WinxSwitchBuildMatchesBoard (Board) ||
      (Board != WinxSwitchBoardIcosa && Board != WinxSwitchBoardIowa && Board != WinxSwitchBoardAula))
    return EFI_UNSUPPORTED;
  // Do not disturb an external output retained by a previous owner.
  if (!(MmioRead32 (0x60006004) & BIT26) ||
      !(MmioRead32 (0x6000628c) & BIT23) || !(MmioRead32 (0x600062a4) & BIT15))
    return EFI_NOT_READY;
  Pin = MmioRead32 (WINX_DP_HPD_PAD);
  Cnf = MmioRead32 (WINX_DP_HPD_CNF);
  Oe = MmioRead32 (WINX_DP_HPD_OE);
  if ((Pin & BIT7) && (Pin & WINX_DP_HPD_MASK) != WINX_DP_HPD_VALUE)
    return EFI_ACCESS_DENIED;
  MmioWrite32 (WINX_DP_HPD_OE, Oe & ~BIT1);
  MmioWrite32 (WINX_DP_HPD_PAD, (Pin & ~WINX_DP_HPD_MASK) | WINX_DP_HPD_VALUE);
  MmioWrite32 (WINX_DP_HPD_CNF, Cnf & ~BIT1);
  if ((MmioRead32 (WINX_DP_HPD_PAD) & WINX_DP_HPD_MASK) == WINX_DP_HPD_VALUE &&
      !(MmioRead32 (WINX_DP_HPD_CNF) & BIT1) && !(MmioRead32 (WINX_DP_HPD_OE) & BIT1))
    return EFI_SUCCESS;
  MmioWrite32 (WINX_DP_HPD_PAD, (MmioRead32 (WINX_DP_HPD_PAD) & ~WINX_DP_HPD_MASK) | (Pin & WINX_DP_HPD_MASK));
  MmioWrite32 (WINX_DP_HPD_CNF, (MmioRead32 (WINX_DP_HPD_CNF) & ~BIT1) | (Cnf & BIT1));
  MmioWrite32 (WINX_DP_HPD_OE, (MmioRead32 (WINX_DP_HPD_OE) & ~BIT1) | (Oe & BIT1));
  return EFI_DEVICE_ERROR;
}
