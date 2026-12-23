// SPDX-License-Identifier: BSD-2-Clause-Patent
#include "PlatformBm.h"
#ifdef SWITCH_B01_USB
#include <Protocol/SimpleFileSystem.h>
#include "../../Platforms/Switch/SwitchBoardDetect.h"
VOID PlatformB01UsbPrepareBeforeBoot (EFI_DEVICE_PATH_PROTOCOL *BootPath)
{
  EFI_HANDLE Volume = NULL;
  EFI_DEVICE_PATH_PROTOCOL *Remaining = BootPath;
  WINX_SWITCH_BOARD Board=WinxSwitchDetectBoard().Board;
  EFI_STATUS Status;
  if (!BootPath || !WinxSwitchBuildMatchesBoard(Board) ||
      (Board!=WinxSwitchBoardIowa && Board!=WinxSwitchBoardAula)) return;
  Status=gBS->LocateDevicePath(&gEfiSimpleFileSystemProtocolGuid,&Remaining,&Volume);
  if (EFI_ERROR(Status)) Volume=NULL;
  // Even a missing Windows volume must revoke a previous preparation's tag.
  Status=WinxPrepareWindowsDevice(Volume,L"\\SwitchWOA\\Usb\\B01UsbPrepare.efi","XSTA");
  if (EFI_ERROR(Status)) Print(L"Board USB preparation: %r; host remains hidden.\r\n",Status);
}
#endif
