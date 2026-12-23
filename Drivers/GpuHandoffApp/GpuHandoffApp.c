// SPDX-License-Identifier: GPL-2.0-only
/* GpuHandoff.efi - bring-up tool for the GM20B hand-off, run from the UEFI Shell.
 *
 *   fs0:\> GpuHandoff.efi          read-only: print the GPU isolation state
 *   fs0:\> GpuHandoff.efi -pmic    read the board regulator and enable state
 *   fs0:\> GpuHandoff.efi -fix     apply gpu_handoff_prepare() and print before/after
 *
 * Use it while developing the Windows TegraGpu driver or the hand-off logic: no BL33
 * rebuild is needed, and it shows exactly what the Windows driver's tg_gpu_power_up()
 * will see (it needs RESET_X bit 24 and CLAMP bit 0 both set, otherwise it returns BUSY).
 * HIDREV and ODM4 select the retail board. Iowa inventory builds require SWITCH_IOWA_GPU to restore isolation.
 * It never powers the GPU. Not run on hardware yet.
 */
#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/IoLib.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/ShellParameters.h>
#include <Library/I2cLib.h>
#include "../../Library/PlatformBootManagerLib/GpuHandoff.h"
#include "../../Platforms/Switch/SwitchBoardDetect.h"

STATIC UINT32 AppRead32 (VOID *Context, UINT32 Address)
{
  (VOID)Context;
  return MmioRead32 (Address);
}

STATIC VOID AppWrite32 (VOID *Context, UINT32 Address, UINT32 Value)
{
  (VOID)Context;
  MmioWrite32 (Address, Value);
  MemoryFence ();
}

STATIC VOID AppDelay (VOID *Context, UINT32 Microseconds)
{
  (VOID)Context;
  gBS->Stall (Microseconds);
}

STATIC BOOLEAN
HasArgument (IN EFI_HANDLE ImageHandle, IN CONST CHAR16 *Name)
{
  EFI_SHELL_PARAMETERS_PROTOCOL  *Parameters = NULL;
  UINTN                          Index;

  if (EFI_ERROR (gBS->HandleProtocol (ImageHandle, &gEfiShellParametersProtocolGuid,
                                      (VOID **)&Parameters)) || Parameters == NULL) {
    return FALSE;
  }
  for (Index = 1; Index < Parameters->Argc; ++Index) {
    if (StrCmp (Parameters->Argv[Index], Name) == 0) {
      return TRUE;
    }
  }
  return FALSE;
}

/* Source values are pinned in Platforms/Switch/README.md. Read the existing
 * bus configuration and regulator state only when requested from the shell. */
STATIC EFI_STATUS
PrintPmicState (IN WINX_SWITCH_BOARD Board)
{
  UINT32 Clock = MmioRead32 (WINX_I2C5_CLOCK_ENABLE);
  UINT32 Reset = MmioRead32 (WINX_I2C5_RESET);
  UINT8 Address;
  CONST UINT8 IcosaRegs[] = { 0, 1, 2, 3, 4, 5 };
  CONST UINT8 B01Regs[] = { 0x06, 0x23 };
  CONST UINT8 *Regs;
  UINTN Count;
  if (Clock == MAX_UINT32 || Reset == MAX_UINT32 ||
      !(Clock & WINX_I2C5_GATE) || (Reset & WINX_I2C5_GATE)) {
    return EFI_NOT_READY;
  }
  if (Board == WinxSwitchBoardIcosa) {
    Address = 0x1C;
    Regs = IcosaRegs;
    Count = ARRAY_SIZE (IcosaRegs);
  } else {
    UINT32 Odm28 = MmioRead32 (WINX_FUSE_ODM28_ADDRESS);
    if (Odm28 == MAX_UINT32) return EFI_DEVICE_ERROR;
    Address = (Odm28 & 1) ? 0x33 : 0x31;
    Print (L"MAX77812 phase ODM28 %08x\r\n", Odm28);
    Regs = B01Regs;
    Count = ARRAY_SIZE (B01Regs);
  }
  for (UINTN Index = 0; Index < Count; ++Index) {
    UINT8 Value, Reg = Regs[Index];
    if (!i2c_xfer_packet (I2C_5, Address, &Reg, 1, &Value, 1))
      return EFI_DEVICE_ERROR;
    Print (L"PMIC %02x reg %02x = %02x\r\n", Address, Reg, Value);
  }
  if (Board == WinxSwitchBoardIcosa) {
    UINT8 Reg = 0x3C, Value; // MAX77620 GPIO6, the Icosa GPU enable signal.
    if (!i2c_xfer_packet (I2C_5, 0x3C, &Reg, 1, &Value, 1))
      return EFI_DEVICE_ERROR;
    Print (L"MAX77620 GPIO6 = %02x\r\n", Value);
  }
  return EFI_SUCCESS;
}

STATIC VOID
PrintState (IN CONST CHAR16 *Title)
{
  UINT32  Reset = MmioRead32 (GH_CAR_RESET_X);
  UINT32  Clamp = MmioRead32 (GH_PMC_GPU_CLAMP);
  UINT32  Clock = MmioRead32 (GH_CAR_CLOCK_X);

  Print (L"%s: RESET_X %08x  CLAMP %08x  CLOCK_X %08x  -> %s\r\n", Title, Reset, Clamp, Clock,
         gh_is_cold (Reset, Clamp) ? L"cold (driver can take it)" : L"NOT cold (driver returns BUSY)");
}

EFI_STATUS
EFIAPI
UefiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  CONST struct gpu_handoff_io  Io = { NULL, AppRead32, AppWrite32, AppDelay };
  struct gpu_handoff_report    Report;
  WINX_SWITCH_BOARD_INFO       Board = WinxSwitchDetectBoard ();
  UINT32                      Expected = Board.HidRev & GH_HIDREV_MASK;

  (VOID)SystemTable;
  Print (L"GpuHandoff: %s, HIDREV %08x, ODM4 %08x\r\n",
         WinxSwitchBoardName (Board.Board), Board.HidRev, Board.Odm4);
  if (Board.Board == WinxSwitchBoardUnknown || !WinxSwitchBuildMatchesBoard (Board.Board)) {
    return EFI_UNSUPPORTED;
  }
  if (HasArgument (ImageHandle, L"-pmic")) {
    if (HasArgument (ImageHandle, L"-fix")) return EFI_INVALID_PARAMETER;
    return PrintPmicState (Board.Board);
  }
  PrintState (L"before");
  if (HasArgument (ImageHandle, L"-fix")) {
#ifndef SWITCH_IOWA_GPU
    if (Board.Board == WinxSwitchBoardIowa) {
      Print (L"Iowa GPU hand-off: observation only.\r\n");
      return EFI_UNSUPPORTED;
    }
#endif
    enum gpu_handoff_result  Result = gpu_handoff_prepare (&Io, Expected, &Report);
    Print (L"gpu_handoff_prepare = %u (0 cold, 1 restored, 2 bad arg, 3 wrong SoC, 4 bus error, 5 MC drain timeout, 6 not isolated)\r\n",
           (UINT32)Result);
    PrintState (L"after ");
  }
  return EFI_SUCCESS;
}
