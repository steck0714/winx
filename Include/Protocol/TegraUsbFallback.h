/** @file
  Optional Tegra USB1 EHCI fallback, activated only after XhciDxeTegra fails.

  SPDX-License-Identifier: GPL-2.0-only
**/

#ifndef TEGRA_USB_FALLBACK_PROTOCOL_H_
#define TEGRA_USB_FALLBACK_PROTOCOL_H_

#include <Uefi.h>

#define TEGRA_USB_FALLBACK_PROTOCOL_GUID \
  { 0xd315c17b, 0x7d8b, 0x44e4, { 0x90, 0x38, 0x63, 0x7a, 0x58, 0x11, 0x2c, 0x91 } }

typedef struct _TEGRA_USB_FALLBACK_PROTOCOL TEGRA_USB_FALLBACK_PROTOCOL;

typedef
EFI_STATUS
(EFIAPI *TEGRA_USB_FALLBACK_START_EHCI)(
  IN  TEGRA_USB_FALLBACK_PROTOCOL  *This,
  OUT EFI_HANDLE                   *Controller
  );

struct _TEGRA_USB_FALLBACK_PROTOCOL {
  TEGRA_USB_FALLBACK_START_EHCI  StartEhci;
};

extern EFI_GUID  gTegraUsbFallbackProtocolGuid;

#endif
