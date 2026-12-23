// SPDX-License-Identifier: GPL-2.0-only
// Exercise the boot manager and shell paths with simulated cold hardware.
#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/ShellParameters.h>
#include "../../../Platforms/Switch/SwitchBoardDetect.h"
#include "../../../Library/PlatformBootManagerLib/GpuHandoff.h"
#include <assert.h>
#include <stdio.h>

extern VOID PlatformGpuHandoffBeforeBoot (VOID);
extern EFI_STATUS EFIAPI UefiMain (EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable);

static UINT32 mHid, mOdm;
static unsigned mGpuReads, mEvents, mPmicReads;
static UINT32 mOdm28;
static BOOLEAN mBusOn = TRUE, mPmicFails;
static EFI_EVENT_NOTIFY mNotify;
static CHAR16 *mArgs[] = { L"GpuHandoff", L"-fix" };
static EFI_SHELL_PARAMETERS_PROTOCOL mParams = { .Argv = mArgs, .Argc = 1 };
EFI_GUID gEfiShellParametersProtocolGuid = { 0 };

UINT32 EFIAPI MmioRead32 (UINTN Address)
{
  if (Address == WINX_APB_MISC_GP_HIDREV) return mHid;
  if (Address == WINX_FUSE_ODM4_ADDRESS) return mOdm;
  if (Address == 0x60006014) return mBusOn ? (1u << 15) : 0;
  if (Address == 0x60006008) return 0;
  if (Address == 0x7000FA40) return mOdm28;
  ++mGpuReads;
  switch (Address) {
    case GH_CAR_RESET_X: return GH_GPU_GATE;
    case GH_PMC_GPU_CLAMP: return 1;
    case GH_CAR_CLOCK_X: return 0;
    default: assert (0); return 0;
  }
}

int i2c_xfer_packet (UINT32 Bus, UINT32 Address, CONST UINT8 *Tx, UINT32 TxBytes,
                     UINT8 *Rx, UINT32 RxBytes)
{
  assert (Bus == 4 && TxBytes == 1 && RxBytes == 1 && Tx && Rx);
  if (EXPECTED_BOARD == WinxSwitchBoardIcosa) {
    assert ((Address == 0x1C && *Tx < 6) || (Address == 0x3C && *Tx == 0x3C));
  } else {
    assert (Address == (mOdm28 & 1 ? 0x33u : 0x31u));
    assert (*Tx == 6 || *Tx == 0x23);
  }
  ++mPmicReads;
  *Rx = 0;
  return !mPmicFails;
}

UINT32 EFIAPI MmioWrite32 (UINTN Address, UINT32 Value)
{
  (VOID)Address;
  assert (!"Unexpected register write");
  return Value;
}

VOID EFIAPI MemoryFence (VOID) {}

UINTN EFIAPI Print (CONST CHAR16 *Format, ...)
{
  (VOID)Format;
  return 0;
}

INTN EFIAPI StrCmp (CONST CHAR16 *Left, CONST CHAR16 *Right)
{
  while (*Left && *Left == *Right) { ++Left; ++Right; }
  return (INTN)*Left - (INTN)*Right;
}

static EFI_STATUS EFIAPI ShellParams (EFI_HANDLE Image, EFI_GUID *Protocol, VOID **Interface)
{
  (VOID)Image;
  assert (Protocol == &gEfiShellParametersProtocolGuid);
  *Interface = &mParams;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI ArmEvent (UINT32 Type, EFI_TPL Tpl, EFI_EVENT_NOTIFY Notify,
                                  VOID *Context, EFI_EVENT *Event)
{
  assert (Type == EVT_SIGNAL_EXIT_BOOT_SERVICES && Tpl == TPL_NOTIFY && !Context && Notify);
  ++mEvents;
  mNotify = Notify;
  *Event = &mEvents;
  return EFI_SUCCESS;
}

static EFI_BOOT_SERVICES mServices = { .HandleProtocol = ShellParams, .CreateEvent = ArmEvent };
EFI_BOOT_SERVICES *gBS = &mServices;

int main (void)
{
  static const struct { UINT32 Hid, Odm; } ids[] = {
    { 0, 0 }, { 0x2110, 4 }, { 0x2120, 0x10000 }, { 0x2120, 0x20000 }, { 0x2120, 0x40000 }
  };
  for (unsigned i = 0; i < ARRAY_SIZE (ids); ++i) {
    if (i == EXPECTED_BOARD) continue;
    mHid = ids[i].Hid;
    mOdm = ids[i].Odm;
    assert (UefiMain (NULL, NULL) == EFI_UNSUPPORTED);
#if !defined(SWITCH_BOARD_IOWA) || defined(SWITCH_IOWA_GPU)
    PlatformGpuHandoffBeforeBoot ();
#endif
    assert (mGpuReads == 0 && mEvents == 0);
  }
  mHid = ids[EXPECTED_BOARD].Hid;
  mOdm = ids[EXPECTED_BOARD].Odm;
  assert (UefiMain (NULL, NULL) == EFI_SUCCESS && mGpuReads == 3);
  mParams.Argc = 2;
#if defined(SWITCH_BOARD_IOWA) && !defined(SWITCH_IOWA_GPU)
  assert (UefiMain (NULL, NULL) == EFI_UNSUPPORTED && mGpuReads == 6 && mEvents == 0);
#else
  assert (UefiMain (NULL, NULL) == EFI_SUCCESS);
  PlatformGpuHandoffBeforeBoot ();
  PlatformGpuHandoffBeforeBoot ();
  assert (mEvents == 1);
  unsigned prior = mGpuReads;
  mNotify (&mEvents, NULL);
  assert (mGpuReads > prior);
#endif
  mParams.Argc = 2;
  mArgs[1] = L"-pmic";
  assert (UefiMain (NULL, NULL) == EFI_SUCCESS);
  assert (mPmicReads == (EXPECTED_BOARD == WinxSwitchBoardIcosa ? 7u : 2u));
  unsigned reads = mPmicReads;
  mBusOn = FALSE;
  assert (UefiMain (NULL, NULL) == EFI_NOT_READY && mPmicReads == reads);
  mBusOn = TRUE;
  mOdm28 = 1;
  assert (UefiMain (NULL, NULL) == EFI_SUCCESS);
  mPmicFails = TRUE;
  assert (UefiMain (NULL, NULL) == EFI_DEVICE_ERROR);
  puts ("board-specific EFI hand-off passed");
  return 0;
}
