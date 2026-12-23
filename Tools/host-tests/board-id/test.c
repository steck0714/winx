// SPDX-License-Identifier: BSD-2-Clause-Patent
#include "../../../Platforms/Switch/SwitchBoardDetect.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static UINT32 hidrev, odm4;
static unsigned reads;

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "check failed at line %d\n", __LINE__); exit(1); } } while (0)

UINT32 EFIAPI MmioRead32 (UINTN Address)
{
  ++reads;
  if (Address == WINX_APB_MISC_GP_HIDREV && reads == 1) return hidrev;
  CHECK (Address == WINX_FUSE_ODM4_ADDRESS && reads == 2);
  return odm4;
}

int main (void)
{
  static const struct {
    UINT32 Hid, Odm;
    WINX_SWITCH_BOARD Board;
    const char *Sku;
    unsigned Reads;
  } cases[] = {
    { 0x2110, 0x00000004, WinxSwitchBoardIcosa, "HAC-001", 2 },
    { 0x12121, 0x000104f8, WinxSwitchBoardIowa, "HAC-001-01", 2 },
    { 0x2121, 0x00020000, WinxSwitchBoardHoag, "HDH-001", 2 },
    { 0x2120, 0x000400f8, WinxSwitchBoardAula, "HEG-001", 2 },
    { 0x2110, 0x00000100, WinxSwitchBoardUnknown, "Unknown", 2 },
    { 0x2110, 0x00020000, WinxSwitchBoardUnknown, "Unknown", 2 },
    { 0x2120, 0x00030000, WinxSwitchBoardUnknown, "Unknown", 2 },
    { 0x2120, 0x00040100, WinxSwitchBoardUnknown, "Unknown", 2 },
    { 0x2120, 0x00020004, WinxSwitchBoardUnknown, "Unknown", 2 },
    { 0x2120, 0xffffffff, WinxSwitchBoardUnknown, "Unknown", 2 },
    { 0x2110, 0, WinxSwitchBoardUnknown, "Unknown", 2 },
    { 0x2130, 0x00020000, WinxSwitchBoardUnknown, "Unknown", 1 },
    { 0x3020, 0x00040000, WinxSwitchBoardUnknown, "Unknown", 1 },
    { 0xffffffff, 0xffffffff, WinxSwitchBoardUnknown, "Unknown", 1 },
    { 0, 0, WinxSwitchBoardUnknown, "Unknown", 1 },
  };
  for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
    hidrev = cases[i].Hid;
    odm4 = cases[i].Odm;
    reads = 0;
    WINX_SWITCH_BOARD_INFO board = WinxSwitchDetectBoard ();
#ifdef SWITCH_QEMU_TEST
    CHECK (board.Board == WinxSwitchBoardUnknown && reads == 0);
#else
    CHECK (board.Board == cases[i].Board && reads == cases[i].Reads);
    CHECK (!strcmp (WinxSwitchProduct (board.Board)->Sku, cases[i].Sku));
    if (board.Board == WinxSwitchBoardHoag)
      CHECK (!strcmp (WinxSwitchProduct (board.Board)->Product, "Nintendo Switch Lite (HDH-001)"));
#endif
    CHECK (WinxSwitchBuildHasPinnedBoard () == (EXPECTED_BOARD != WinxSwitchBoardUnknown));
    CHECK (WinxSwitchBuildMatchesBoard (board.Board) ==
           (EXPECTED_BOARD == WinxSwitchBoardUnknown || EXPECTED_BOARD == board.Board));
  }
  puts ("board identity and target selection passed");
  return 0;
}
