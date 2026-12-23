#
#  Copyright (c) 2011-2015, ARM Limited. All rights reserved.
#  Copyright (c) 2014, Linaro Limited. All rights reserved.
#  Copyright (c) 2015 - 2016, Intel Corporation. All rights reserved.
#  Copyright (c) 2018-2020, Bingxing Wang. All rights reserved.
#
#  This program and the accompanying materials
#  are licensed and made available under the terms and conditions of the BSD License
#  which accompanies this distribution.  The full text of the license may be found at
#  http://opensource.org/licenses/bsd-license.php
#
#  THE PROGRAM IS DISTRIBUTED UNDER THE BSD LICENSE ON AN "AS IS" BASIS,
#  WITHOUT WARRANTIES OR REPRESENTATIONS OF ANY KIND, EITHER EXPRESS OR IMPLIED.
#
#

################################################################################
#
# Defines Section - statements that will be processed to create a Makefile.
#
################################################################################
[Defines]
  # R392 (hayato41200): embed NVIDIA's XUSB firmware in the image (private builds only; see Firmware/README.md)
  DEFINE EMBED_XUSB_FIRMWARE     = FALSE
  PLATFORM_NAME                  = NintendoSwitch
  PLATFORM_GUID                  = f5e5d453-b715-4e01-8c50-fb298a273fd7
  PLATFORM_VERSION               = 0.1
  DSC_SPECIFICATION              = 0x00010005
  OUTPUT_DIRECTORY               = Build/NintendoSwitch-$(ARCH)
  SUPPORTED_ARCHITECTURES        = AARCH64
  BUILD_TARGETS                  = DEBUG|RELEASE
  SKUID_IDENTIFIER               = DEFAULT
  FLASH_DEFINITION               = NintendoSwitchPkg/NintendoSwitch.fdf
  DEFINE LITE_BLUETOOTH_FLAGS   =
  DEFINE LITE_BACKLIGHT_FLAGS  =
  DEFINE LITE_BOOT_SD_FLAGS    =
  DEFINE LITE_XUSB_FLAGS        =
  DEFINE LITE_GPU_FLAGS         =
  DEFINE IOWA_GPU_FLAGS         =
  DEFINE GPU_HANDOFF_FLAGS      =
  DEFINE B01_USB_FLAGS         =
  DEFINE B01_AUDIO_FLAGS       =
  DEFINE DOCK_DISPLAY_FLAGS     =
  DEFINE JOYCON_FLAGS           =
  DEFINE GPU_DISPLAY_FLAGS      =
  DEFINE SWITCH_BOARD_FLAGS    =
!ifdef SWITCH_BOARD_ERISTA
  DEFINE SWITCH_BOARD_FLAGS    = -DSWITCH_BOARD_ERISTA=1 -DSWITCH_BOARD_ICOSA=1
!ifdef SWITCH_BOARD_MARIKO
    !error "Select only one Switch board profile"
!endif
!ifdef SWITCH_BOARD_OLED
    !error "Select only one Switch board profile"
!endif
!ifdef SWITCH_LITE_TOUCH
    !error "SWITCH_BOARD_ERISTA cannot be combined with the Lite profile"
!endif
!endif
!ifdef SWITCH_BOARD_MARIKO
  DEFINE SWITCH_BOARD_FLAGS    = -DSWITCH_BOARD_MARIKO=1 -DSWITCH_BOARD_IOWA=1
!ifdef SWITCH_BOARD_OLED
    !error "Select only one Switch board profile"
!endif
!ifdef SWITCH_LITE_TOUCH
    !error "SWITCH_BOARD_MARIKO cannot be combined with the Lite profile"
!endif
!endif
!ifdef SWITCH_BOARD_OLED
  DEFINE SWITCH_BOARD_FLAGS    = -DSWITCH_BOARD_OLED=1 -DSWITCH_BOARD_AULA=1
!ifdef SWITCH_LITE_TOUCH
    !error "SWITCH_BOARD_OLED cannot be combined with the Lite profile"
!endif
!endif
!ifdef SWITCH_LITE_TOUCH
  DEFINE SWITCH_BOARD_FLAGS    = -DSWITCH_BOARD_LITE=1 -DSWITCH_BOARD_HOAG=1
!endif
!ifdef SWITCH_LITE_GPU
  !ifndef SWITCH_HEKATE
    !error "SWITCH_LITE_GPU requires the Hekate HDH-001 boot chain"
  !endif
  !ifndef SWITCH_LITE_TOUCH
    !error "SWITCH_LITE_GPU requires the HDH-001 board profile"
  !endif
  !ifndef SWITCH_LITE_PERFORMANCE
    !error "SWITCH_LITE_GPU requires the reserved BL33 environment"
  !endif
  !ifndef SWITCH_LITE_FAN
    !error "SWITCH_LITE_GPU requires the Lite fan/PMIC owner"
  !endif
  !ifndef SWITCH_LITE_BOOT_SD
    !error "SWITCH_LITE_GPU requires the bounded Windows boot profile"
  !endif
  DEFINE LITE_GPU_FLAGS = -DSWITCH_LITE_GPU=1
!endif
  DEFINE LITE_GPU_IRQ_FLAGS =
!ifdef SWITCH_LITE_GPU_IRQ
  !ifndef SWITCH_LITE_GPU
    !error "SWITCH_LITE_GPU_IRQ requires SWITCH_LITE_GPU"
  !endif
  DEFINE LITE_GPU_IRQ_FLAGS = -DSWITCH_LITE_GPU_IRQ=1
!endif
!ifdef SWITCH_ERISTA_GPU
  !ifndef SWITCH_WOA
    !error "SWITCH_ERISTA_GPU requires SWITCH_WOA for the I2C5/SwitchFan power provider"
  !endif
  !ifndef SWITCH_BOARD_ERISTA
    !error "SWITCH_ERISTA_GPU requires the T210/Icosa board profile"
  !endif
  !ifndef SWITCH_HEKATE
    !error "SWITCH_ERISTA_GPU requires the Hekate boot chain"
  !endif
  !ifdef SWITCH_OLED_GPU
    !error "Select only one of SWITCH_ERISTA_GPU and SWITCH_OLED_GPU"
  !endif
  DEFINE GPU_HANDOFF_FLAGS = -DSWITCH_ERISTA_GPU=1
!endif
!ifdef SWITCH_IOWA_GPU
  !ifdef SWITCH_WOA
    !error "Iowa/Aula GPU profiles use their dedicated SwitchFan/SPB devices"
  !endif
  !ifndef SWITCH_FAN_DUTY
    !error "Iowa/Aula GPU profiles require an explicit startup fan duty"
  !endif
  !ifndef SWITCH_BOARD_MARIKO
    !error "SWITCH_IOWA_GPU requires the Iowa board profile"
  !endif
  !ifndef SWITCH_HEKATE
    !error "SWITCH_IOWA_GPU requires the Hekate boot chain"
  !endif
  DEFINE IOWA_GPU_FLAGS = -DSWITCH_IOWA_GPU=1
  DEFINE GPU_HANDOFF_FLAGS = -DSWITCH_IOWA_GPU=1
!endif
!ifdef SWITCH_OLED_GPU
  !ifdef SWITCH_WOA
    !error "Iowa/Aula GPU profiles use their dedicated SwitchFan/SPB devices"
  !endif
  !ifndef SWITCH_FAN_DUTY
    !error "Iowa/Aula GPU profiles require an explicit startup fan duty"
  !endif
  !ifndef SWITCH_BOARD_OLED
    !error "SWITCH_OLED_GPU requires the T214/Aula (OLED) board profile"
  !endif
  !ifndef SWITCH_HEKATE
    !error "SWITCH_OLED_GPU requires the Hekate boot chain"
  !endif
  !ifdef SWITCH_LITE_GPU
    !error "Select only one of SWITCH_LITE_GPU and SWITCH_OLED_GPU"
  !endif
  DEFINE GPU_HANDOFF_FLAGS = -DSWITCH_OLED_GPU=1
!endif
!ifdef SWITCH_B01_USB
  !ifndef SWITCH_IOWA_GPU
    !ifndef SWITCH_OLED_GPU
      !error "SWITCH_B01_USB requires the actual Iowa/Aula I2C and GPU profile"
    !endif
  !endif
  !ifdef SWITCH_ACPI_EHCI
    !error "Only XUSB may own the selected B01 USB-C port"
  !endif
  DEFINE SWITCH_ACPI_XHCI = 1
  DEFINE B01_USB_FLAGS = -DSWITCH_B01_USB=1
!endif
!ifdef SWITCH_B01_AUDIO
  !ifndef SWITCH_IOWA_GPU
    !ifndef SWITCH_OLED_GPU
      !error "SWITCH_B01_AUDIO requires the actual Iowa/Aula GPU and I2C profile"
    !endif
  !endif
  DEFINE B01_AUDIO_FLAGS = -DSWITCH_B01_AUDIO=1
!endif
!ifdef SWITCH_ERISTA_DISPLAY
  !ifndef SWITCH_ERISTA_GPU
    !error "SWITCH_ERISTA_DISPLAY requires the Icosa GPU and power profile"
  !endif
  DEFINE GPU_DISPLAY_FLAGS = -DSWITCH_ERISTA_DISPLAY=1
!endif
!ifdef SWITCH_IOWA_DISPLAY
  !ifndef SWITCH_IOWA_GPU
    !error "SWITCH_IOWA_DISPLAY requires the Iowa GPU and power profile"
  !endif
  DEFINE GPU_DISPLAY_FLAGS = -DSWITCH_IOWA_DISPLAY=1
!endif
!ifdef SWITCH_DOCK_DISPLAY
  !ifdef SWITCH_LITE_SYSTEM
    !error "Hoag has no dock DisplayPort route"
  !endif
  !ifndef SWITCH_ERISTA_DISPLAY
    !ifndef SWITCH_IOWA_DISPLAY
      !ifndef SWITCH_OLED_GPU
        !error "Dock display requires an actual Icosa/Iowa/Aula display profile"
      !endif
    !endif
  !endif
  !ifndef SWITCH_ERISTA_DISPLAY
    !ifndef SWITCH_B01_USB
      !error "Iowa/Aula dock display requires the BM92/SPB USB profile"
    !endif
  !endif
  DEFINE DOCK_DISPLAY_FLAGS = -DSWITCH_DOCK_DISPLAY=1
!endif
!ifdef SWITCH_LITE_XUSB
  !ifndef SWITCH_WIFI_RUNTIME
    !error "SWITCH_LITE_XUSB requires the B01 shared PCIe/UPHY preparation"
  !endif
  !ifndef SWITCH_LITE_SYSTEM
    !error "SWITCH_LITE_XUSB requires the Lite battery and I2C1"
  !endif
  !ifdef SWITCH_ACPI_EHCI
    !error "Only XUSB owns the Lite USB-C port"
  !endif
  DEFINE SWITCH_ACPI_XHCI = 1
  DEFINE LITE_XUSB_FLAGS = -DSWITCH_LITE_XUSB=1
!endif
!ifdef SWITCH_JOYCON
  !ifndef SWITCH_HEKATE
    !error "Detachable Joy-Con requires the Hekate rail handoff"
  !endif
  !ifdef SWITCH_LITE_TOUCH
    !error "Hoag uses its own SIO driver, not detachable Joy-Con"
  !endif
  !ifdef SWITCH_LITE_SIO
    !error "SIO and detachable Joy-Con cannot share UART-C"
  !endif
  !ifdef SWITCH_SERIAL_8250
    !error "UART-B debug serial and Joy-Con cannot own the same port"
  !endif
  !ifndef SWITCH_ERISTA_GPU
    !ifndef SWITCH_IOWA_GPU
      !ifndef SWITCH_OLED_GPU
        !error "Joy-Con requires an actual Icosa/Iowa/Aula board profile"
      !endif
    !endif
  !endif
  !ifndef SWITCH_FAN_DUTY
    !error "Joy-Con requires existing FanDxe to prepare the shared battery 5V supply"
  !endif
  DEFINE JOYCON_FLAGS = -DSWITCH_JOYCON=1
!endif
  DEFINE LITE_SIO_FLAGS         =
!ifdef SWITCH_LITE_SIO
  DEFINE LITE_SIO_FLAGS         = -DSWITCH_LITE_SIO=1
  !ifndef SWITCH_LITE_TOUCH
    !error "SWITCH_LITE_SIO requires the HDH-001 GPIO profile"
  !endif
!endif
  DEFINE WIFI_RUNTIME_FLAGS   =
!ifdef SWITCH_WIFI_RUNTIME
  DEFINE WIFI_RUNTIME_FLAGS   = -DSWITCH_WIFI_RUNTIME=1
  !ifndef SWITCH_HEKATE
    !error "SWITCH_WIFI_RUNTIME requires the Hekate Home boot chain"
  !endif
  !ifndef SWITCH_LITE_BOOT_SD
    !error "SWITCH_WIFI_RUNTIME requires the bounded Home boot profile"
  !endif
  !ifndef SWITCH_LITE_POWER
    !error "SWITCH_WIFI_RUNTIME requires the I2C5 power profile"
  !endif
  !ifdef SWITCH_WIFI_ERISTA
    !error "Select only one of SWITCH_WIFI_RUNTIME and SWITCH_WIFI_ERISTA"
  !endif
!endif
  DEFINE WIFI_ERISTA_FLAGS    =
!ifdef SWITCH_WIFI_ERISTA
  DEFINE WIFI_ERISTA_FLAGS    = -DSWITCH_WIFI_ERISTA=1
  !ifndef SWITCH_BOARD_ERISTA
    !error "SWITCH_WIFI_ERISTA requires the T210/Icosa board profile"
  !endif
  !ifndef SWITCH_HEKATE
    !error "SWITCH_WIFI_ERISTA requires the Hekate boot chain"
  !endif
!endif
!ifdef SWITCH_LITE_BOOT_SD
  DEFINE LITE_BOOT_SD_FLAGS    = -DSWITCH_LITE_BOOT_SD=1
  !ifndef SWITCH_LITE_TOUCH
    !error "SWITCH_LITE_BOOT_SD requires the HDH-001 profile"
  !endif
  !ifndef SWITCH_ACPI_SD_NVTSDHC
    !error "SWITCH_LITE_BOOT_SD requires the bounded nvtsdhc Home boot path"
  !endif
!endif
!ifdef SWITCH_LITE_BACKLIGHT
  DEFINE LITE_BACKLIGHT_FLAGS  = -DSWITCH_LITE_BACKLIGHT=1
  !ifndef SWITCH_LITE_FAN
    !error "SWITCH_LITE_BACKLIGHT requires the shared Lite fan profile"
  !endif
!endif
!ifdef SWITCH_LITE_BLUETOOTH
  DEFINE LITE_BLUETOOTH_FLAGS   = -DSWITCH_LITE_BLUETOOTH=1
  !ifndef SWITCH_LITE_POWER
    !error "SWITCH_LITE_BLUETOOTH requires the I2C5 power profile"
  !endif
!endif
  DEFINE LITE_AUDIO_FLAGS       =
!ifdef SWITCH_LITE_AUDIO
  DEFINE LITE_AUDIO_FLAGS       = -DSWITCH_LITE_AUDIO=1
  !ifndef SWITCH_LITE_FAN
    !error "SWITCH_LITE_AUDIO requires the I2C1 fan profile"
  !endif
!endif
  DEFINE LITE_DISPLAY_FLAGS     =
!ifdef SWITCH_LITE_DISPLAY
  DEFINE LITE_DISPLAY_FLAGS     = -DSWITCH_LITE_DISPLAY=1
  !ifndef SWITCH_LITE_TOUCH
    !error "SWITCH_LITE_DISPLAY requires the HDH-001 framebuffer/touch profile"
  !endif
!endif
  DEFINE LITE_SYSTEM_FLAGS      =
!ifdef SWITCH_LITE_SYSTEM
  DEFINE LITE_SYSTEM_FLAGS      = -DSWITCH_LITE_SYSTEM=1
  !ifndef SWITCH_LITE_FAN
    !error "SWITCH_LITE_SYSTEM requires the I2C1 fan profile"
  !endif
  !ifndef SWITCH_LITE_POWER
    !error "SWITCH_LITE_SYSTEM requires the I2C5 power profile"
  !endif
!endif
  DEFINE LITE_PERFORMANCE_FLAGS =
!ifdef SWITCH_LITE_PERFORMANCE
  DEFINE LITE_PERFORMANCE_FLAGS = -DSWITCH_LITE_PERFORMANCE=1
  !ifndef SWITCH_LITE_FAN
    !error "SWITCH_LITE_PERFORMANCE requires Lite fan control"
  !endif
  !ifndef SWITCH_LITE_POWER
    !error "SWITCH_LITE_PERFORMANCE requires the I2C5 power profile"
  !endif
!endif
!ifdef SWITCH_LITE_RESET
  !ifndef SWITCH_LITE_TOUCH
    !error "SWITCH_LITE_RESET requires the HDH-001 profile"
  !endif
!endif
  DEFINE LITE_FAN_FLAGS          =
!ifdef SWITCH_LITE_FAN
  DEFINE LITE_FAN_FLAGS          = -DSWITCH_LITE_FAN=1
  !ifndef SWITCH_LITE_TOUCH
    !error "SWITCH_LITE_FAN requires the HDH-001 touch profile"
  !endif
  !ifndef SWITCH_FAN_DUTY
    !error "SWITCH_LITE_FAN requires an initial SWITCH_FAN_DUTY (normally 76)"
  !endif
!endif
  DEFINE LITE_POWER_FLAGS        =
!ifdef SWITCH_LITE_POWER
  DEFINE LITE_POWER_FLAGS        = -DSWITCH_LITE_POWER=1
  !ifndef SWITCH_LITE_TOUCH
    !error "SWITCH_LITE_POWER requires the HDH-001 touch profile"
  !endif
!endif
  DEFINE LITE_POWER_IRQ_FLAGS    =
!ifdef SWITCH_LITE_POWER_IRQ
  DEFINE LITE_POWER_IRQ_FLAGS    = -DSWITCH_LITE_POWER_IRQ=1
  !ifndef SWITCH_LITE_POWER
    !error "SWITCH_LITE_POWER_IRQ requires SWITCH_LITE_POWER"
  !endif
!endif
  DEFINE LITE_TOUCH_FLAGS        =
!ifdef SWITCH_LITE_TOUCH
  DEFINE LITE_TOUCH_FLAGS        = -DSWITCH_LITE_TOUCH=1
  !ifndef SWITCH_HEKATE
    !error "SWITCH_LITE_TOUCH requires the Hekate handoff"
  !endif
  !ifdef SWITCH_WOA
    !error "Select the Lite profile without Erista WOA bring-up"
  !endif
  !ifdef SWITCH_ACPI_SWOA
    !error "The Lite touch firmware provides its own minimal ACPI devices"
  !endif
!endif
  DEFINE EXCFB_FLAGS             =
!ifdef SWITCH_EXCFB
 !ifdef SWITCH_FB_ROTATE
  DEFINE EXCFB_FLAGS             = -DEXC_FB_ROTATE=$(SWITCH_FB_ROTATE)
 !endif
!endif

[BuildOptions.common.EDKII.DXE_RUNTIME_DRIVER]
  GCC:*_*_AARCH64_DLINK_FLAGS = -z common-page-size=0x10000

[BuildOptions.common]
!ifdef SWITCH_HEKATE
  # Boot chain: hekate (L4T launcher) -> BL31 -> bl33.bin (stub + this FD).
  GCC:*_*_AARCH64_CC_FLAGS = -std=gnu11 -Wno-unused-variable -DSWITCH_BOOT_CHAIN_HEKATE=1 $(SWITCH_BOARD_FLAGS) $(EXCFB_FLAGS) $(LITE_GPU_FLAGS) $(GPU_HANDOFF_FLAGS) $(B01_USB_FLAGS) $(LITE_TOUCH_FLAGS) $(LITE_FAN_FLAGS) $(LITE_PERFORMANCE_FLAGS) $(WIFI_RUNTIME_FLAGS) $(WIFI_ERISTA_FLAGS) $(LITE_XUSB_FLAGS) $(LITE_BOOT_SD_FLAGS)
!else
  GCC:*_*_AARCH64_CC_FLAGS = -Wno-unused-variable $(EXCFB_FLAGS)
!endif
  # ACPI feature switches (preprocessor flags for the ASL). Both off by default.
!ifdef SWITCH_WOA
  # Windows-for-Switch stack (hayato41200): XUSB xHCI + SWOA devices instead of the EHCI stack.
  DEFINE SWITCH_ACPI_XHCI = 1
  DEFINE SWITCH_ACPI_SWOA = 1
!endif
!ifdef SWITCH_ACPI_EMMC
  # Expose the internal eMMC (SDMMC4) to Windows via ACPI: see Dsdt.asl.
  DEFINE ACPI_ASL_EMMC           = -DSWITCH_ACPI_EMMC_ENABLE
!else
  DEFINE ACPI_ASL_EMMC           =
!endif
!ifdef SWITCH_ACPI_XHCI
  # Expose the XUSB xHCI to Windows via ACPI (needs xusb.bin loaded first): see Dsdt.asl.
  DEFINE ACPI_ASL_XHCI           = -DSWITCH_ACPI_XHCI_ENABLE
!else
  DEFINE ACPI_ASL_XHCI           =
!endif
!ifdef SWITCH_ACPI_EHCI
  # Expose the Tegra210 USB1 EHCI (0x7D000000, PNP0D20) to Windows via ACPI: see Dsdt.asl.
  DEFINE ACPI_ASL_EHCI           = -DSWITCH_ACPI_EHCI_ENABLE
!else
  DEFINE ACPI_ASL_EHCI           =
!endif
!ifdef SWITCH_ACPI_EHCI_TXFILL
  # Rewrite TXFILLTUNING (16 << 16) in the EHC0 post-reset _DSM, as Linux does for Tegra30-class EHCI. Value for T210 unconfirmed.
  DEFINE ACPI_ASL_EHCI_TXFILL    = -DSWITCH_ACPI_EHCI_TXFILL
!else
  DEFINE ACPI_ASL_EHCI_TXFILL    =
!endif
!ifdef SWITCH_ACPI_SD_AUTO
  # SDM1 picks nvtsdhc (Windows 11) or sdbus (Windows 10) at run time with _OSI: see Dsdt.asl.
  DEFINE ACPI_ASL_SDNV           = -DSWITCH_ACPI_SD_AUTO
!else
!ifdef SWITCH_ACPI_SD_NVTSDHC
  # SDM1 is described for the Windows-for-Switch nvtsdhc driver (Windows 11): see Dsdt.asl.
  DEFINE ACPI_ASL_SDNV           = -DSWITCH_ACPI_SD_NVTSDHC
!else
  DEFINE ACPI_ASL_SDNV           =
!endif
!endif
!ifdef SWITCH_ACPI_SWOA
  # Windows-for-Switch SWOA0101..0801 devices (GPIO/I2C/battery/fan/touch/power/CPU/RTC): see Dsdt.asl.
  DEFINE ACPI_ASL_SWOA           = -DSWITCH_ACPI_SWOA_ENABLE
!else
  DEFINE ACPI_ASL_SWOA           =
!endif
  GCC:*_*_AARCH64_ASLPP_FLAGS = $(IOWA_GPU_FLAGS) $(SWITCH_BOARD_FLAGS) $(LITE_GPU_FLAGS) $(GPU_HANDOFF_FLAGS) $(GPU_DISPLAY_FLAGS) $(DOCK_DISPLAY_FLAGS) $(JOYCON_FLAGS) $(B01_AUDIO_FLAGS) $(B01_USB_FLAGS) $(LITE_GPU_IRQ_FLAGS) $(LITE_XUSB_FLAGS) $(LITE_SIO_FLAGS) $(WIFI_RUNTIME_FLAGS) $(WIFI_ERISTA_FLAGS) $(LITE_BOOT_SD_FLAGS) $(LITE_BACKLIGHT_FLAGS) $(LITE_BLUETOOTH_FLAGS) $(LITE_AUDIO_FLAGS) $(LITE_DISPLAY_FLAGS) $(LITE_SYSTEM_FLAGS) $(LITE_PERFORMANCE_FLAGS) $(LITE_FAN_FLAGS) $(LITE_POWER_FLAGS) $(LITE_POWER_IRQ_FLAGS) $(LITE_TOUCH_FLAGS) $(ACPI_ASL_SDNV) $(ACPI_ASL_SWOA) $(ACPI_ASL_EMMC) $(ACPI_ASL_XHCI) $(ACPI_ASL_EHCI) $(ACPI_ASL_EHCI_TXFILL)

################################################################################
#
# Pcd Section - list of all EDK II PCD Entries defined by this Platform
#
################################################################################
[PcdsFeatureFlag.common]
  gEmbeddedTokenSpaceGuid.PcdPrePiProduceMemoryTypeInformationHob|TRUE
  gEfiMdeModulePkgTokenSpaceGuid.PcdTurnOffUsbLegacySupport|TRUE

[LibraryClasses.common]
  # ARM Architectural Libraries
  ArmLib|ArmPkg/Library/ArmLib/ArmBaseLib.inf
  RegisterFilterLib|MdePkg/Library/RegisterFilterLibNull/RegisterFilterLibNull.inf
  ImagePropertiesRecordLib|MdeModulePkg/Library/ImagePropertiesRecordLib/ImagePropertiesRecordLib.inf
  VariableFlashInfoLib|MdeModulePkg/Library/BaseVariableFlashInfoLib/BaseVariableFlashInfoLib.inf
  ArmMmuLib|ArmPkg/Library/ArmMmuLib/ArmMmuBaseLib.inf
  ArmPlatformStackLib|ArmPlatformPkg/Library/ArmPlatformStackLib/ArmPlatformStackLib.inf
  CacheMaintenanceLib|ArmPkg/Library/ArmCacheMaintenanceLib/ArmCacheMaintenanceLib.inf
  CpuExceptionHandlerLib|ArmPkg/Library/ArmExceptionLib/ArmExceptionLib.inf
!ifdef SWITCH_EXCFB
  # CPU exception dump (ESR/FAR/ELR/registers) is also drawn on the panel: for diagnosing alignment faults on real hardware.
  DefaultExceptionHandlerLib|NintendoSwitchPkg/Library/FbExceptionHandlerLib/FbExceptionHandlerLib.inf
!else
  DefaultExceptionHandlerLib|ArmPkg/Library/DefaultExceptionHandlerLib/DefaultExceptionHandlerLib.inf
!endif
  ArmDisassemblerLib|ArmPkg/Library/ArmDisassemblerLib/ArmDisassemblerLib.inf
  ArmGenericTimerCounterLib|ArmPkg/Library/ArmGenericTimerPhyCounterLib/ArmGenericTimerPhyCounterLib.inf
  TimeBaseLib|EmbeddedPkg/Library/TimeBaseLib/TimeBaseLib.inf
  TimerLib|NintendoSwitchPkg/Library/SwitchArchTimerLib/SwitchArchTimerLib.inf
  ArmSmcLib|ArmPkg/Library/ArmSmcLib/ArmSmcLib.inf
  ArmHvcLib|ArmPkg/Library/ArmHvcLib/ArmHvcLib.inf
  ArmGicLib|ArmPkg/Drivers/ArmGic/ArmGicLib.inf
  ArmGicArchLib|ArmPkg/Library/ArmGicArchLib/ArmGicArchLib.inf
  
  # Compiler Services
  NULL|ArmPkg/Library/CompilerIntrinsicsLib/CompilerIntrinsicsLib.inf
  CompilerIntrinsicsLib|ArmPkg/Library/CompilerIntrinsicsLib/CompilerIntrinsicsLib.inf
  NULL|MdePkg/Library/BaseStackCheckLib/BaseStackCheckLib.inf
  
  # UEFI Platform Services
  AuthVariableLib|MdeModulePkg/Library/AuthVariableLibNull/AuthVariableLibNull.inf
  BaseLib|MdePkg/Library/BaseLib/BaseLib.inf
  BaseMemoryLib|MdePkg/Library/BaseMemoryLibOptDxe/BaseMemoryLibOptDxe.inf
  BmpSupportLib|MdeModulePkg/Library/BaseBmpSupportLib/BaseBmpSupportLib.inf
  BootLogoLib|MdeModulePkg/Library/BootLogoLib/BootLogoLib.inf
  CapsuleLib|MdeModulePkg/Library/DxeCapsuleLibNull/DxeCapsuleLibNull.inf
  CpuLib|MdePkg/Library/BaseCpuLib/BaseCpuLib.inf
  CustomizedDisplayLib|MdeModulePkg/Library/CustomizedDisplayLib/CustomizedDisplayLib.inf
  DebugLib|NintendoSwitchPkg/Library/BaseDebugLibSerialPort/BaseDebugLibSerialPort.inf
  DebugPrintErrorLevelLib|MdePkg/Library/BaseDebugPrintErrorLevelLib/BaseDebugPrintErrorLevelLib.inf
  DebugAgentLib|MdeModulePkg/Library/DebugAgentLibNull/DebugAgentLibNull.inf
  DebugAgentTimerLib|EmbeddedPkg/Library/DebugAgentTimerLibNull/DebugAgentTimerLibNull.inf
  DevicePathLib|MdePkg/Library/UefiDevicePathLib/UefiDevicePathLib.inf
  DxeServicesTableLib|MdePkg/Library/DxeServicesTableLib/DxeServicesTableLib.inf
  DxeServicesLib|MdePkg/Library/DxeServicesLib/DxeServicesLib.inf
  FileExplorerLib|MdeModulePkg/Library/FileExplorerLib/FileExplorerLib.inf
  HobLib|MdePkg/Library/DxeHobLib/DxeHobLib.inf
  HiiLib|MdeModulePkg/Library/UefiHiiLib/UefiHiiLib.inf
  IoLib|MdePkg/Library/BaseIoLibIntrinsic/BaseIoLibIntrinsic.inf
  NetLib|NetworkPkg/Library/DxeNetLib/DxeNetLib.inf
  DpcLib|NetworkPkg/Library/DxeDpcLib/DxeDpcLib.inf
  UdpIoLib|NetworkPkg/Library/DxeUdpIoLib/DxeUdpIoLib.inf
  IpIoLib|NetworkPkg/Library/DxeIpIoLib/DxeIpIoLib.inf
  OrderedCollectionLib|MdePkg/Library/BaseOrderedCollectionRedBlackTreeLib/BaseOrderedCollectionRedBlackTreeLib.inf
  PcdLib|MdePkg/Library/DxePcdLib/DxePcdLib.inf
  PciLib|MdePkg/Library/BasePciLibCf8/BasePciLibCf8.inf
  PerformanceLib|MdePkg/Library/BasePerformanceLibNull/BasePerformanceLibNull.inf
  PrintLib|MdePkg/Library/BasePrintLib/BasePrintLib.inf
  PeCoffGetEntryPointLib|MdePkg/Library/BasePeCoffGetEntryPointLib/BasePeCoffGetEntryPointLib.inf
  PeCoffExtraActionLib|ArmPkg/Library/DebugPeCoffExtraActionLib/DebugPeCoffExtraActionLib.inf
  PeCoffLib|MdePkg/Library/BasePeCoffLib/BasePeCoffLib.inf
  PciCf8Lib|MdePkg/Library/BasePciCf8Lib/BasePciCf8Lib.inf
  PciLib|MdePkg/Library/BasePciLibCf8/BasePciLibCf8.inf
  PlatformHookLib|MdeModulePkg/Library/BasePlatformHookLibNull/BasePlatformHookLibNull.inf
  SafeIntLib|MdePkg/Library/BaseSafeIntLib/BaseSafeIntLib.inf
  SortLib|MdeModulePkg/Library/UefiSortLib/UefiSortLib.inf
  SynchronizationLib|MdePkg/Library/BaseSynchronizationLib/BaseSynchronizationLib.inf
  TpmMeasurementLib|MdeModulePkg/Library/TpmMeasurementLibNull/TpmMeasurementLibNull.inf
  UefiApplicationEntryPoint|MdePkg/Library/UefiApplicationEntryPoint/UefiApplicationEntryPoint.inf
  UefiBootServicesTableLib|MdePkg/Library/UefiBootServicesTableLib/UefiBootServicesTableLib.inf
  UefiDecompressLib|MdePkg/Library/BaseUefiDecompressLib/BaseUefiDecompressLib.inf
  UefiDriverEntryPoint|MdePkg/Library/UefiDriverEntryPoint/UefiDriverEntryPoint.inf
  UefiHiiServicesLib|MdeModulePkg/Library/UefiHiiServicesLib/UefiHiiServicesLib.inf
  UefiLib|MdePkg/Library/UefiLib/UefiLib.inf
  UefiUsbLib|MdePkg/Library/UefiUsbLib/UefiUsbLib.inf
  UefiBootManagerLib|MdeModulePkg/Library/UefiBootManagerLib/UefiBootManagerLib.inf
  UefiRuntimeServicesTableLib|MdePkg/Library/UefiRuntimeServicesTableLib/UefiRuntimeServicesTableLib.inf
  UefiRuntimeLib|MdePkg/Library/UefiRuntimeLib/UefiRuntimeLib.inf
  VarCheckLib|MdeModulePkg/Library/VarCheckLib/VarCheckLib.inf
  VariablePolicyLib|MdeModulePkg/Library/VariablePolicyLib/VariablePolicyLib.inf
  VariablePolicyHelperLib|MdeModulePkg/Library/VariablePolicyHelperLib/VariablePolicyHelperLib.inf

  # Board / Platform Libraries
  ArmPlatformLib|NintendoSwitchPkg/Library/NintendoSwitchPlatformLib/NintendoSwitchPlatformLib.inf
  PlatformBootManagerLib|NintendoSwitchPkg/Library/PlatformBootManagerLib/PlatformBootManagerLib.inf

  # Device Libraries
  I2cLib|NintendoSwitchPkg/Library/I2cLib/I2cLib.inf
  GpioLib|NintendoSwitchPkg/Library/GpioLib/GpioLib.inf
  EarlyTimerLib|NintendoSwitchPkg/Library/EarlyTimerLib/EarlyTimerLib.inf
  Max7762xPmicLib|NintendoSwitchPkg/Library/Max7762xPmicLib/Max7762xPmicLib.inf
  UtilLib|NintendoSwitchPkg/Library/UtilLib/UtilLib.inf
  ClockLib|NintendoSwitchPkg/Library/ClockLib/ClockLib.inf

  # 16550 Serial
  # SerialPortLib|MdeModulePkg/Library/BaseSerialPortLib16550/BaseSerialPortLib16550.inf
  # PlatformHookLib|MdeModulePkg/Library/BasePlatformHookLibNull/BasePlatformHookLibNull.inf

  # 8250 Serial
!ifdef SWITCH_HEKATE
  # hekate does not bring up a UART for BL33 and its hw_deinit() may have gated the UART
  # clocks; Tegra8250SerialPortLib pokes the registers blindly, which can hang the CPU.
  # Default to the Null lib. For debugging pass -D SWITCH_SERIAL_8250=1 and set uart_port=2
  # (UART-B, matches CONFIG_CONSOLE_SERIAL_TEGRA210_UART_ADDRESS) in the hekate ini entry.
!ifndef SWITCH_SERIAL_8250
  SerialPortLib|MdePkg/Library/BaseSerialPortLibNull/BaseSerialPortLibNull.inf
!else
  SerialPortLib|NintendoSwitchPkg/Library/Tegra8250SerialPortLib/Tegra8250SerialPortLib.inf
!endif
!else
  SerialPortLib|NintendoSwitchPkg/Library/Tegra8250SerialPortLib/Tegra8250SerialPortLib.inf
!endif

  # System Libraries
  EfiResetSystemLib|ArmPkg/Library/ArmPsciResetSystemLib/ArmPsciResetSystemLib.inf

  # Support Libraries
  DmaBounceBufferLib|NintendoSwitchPkg/Library/DmaBounceBufferLib/DmaBounceBufferLib.inf
   NonDiscoverableDeviceRegistrationLib|MdeModulePkg/Library/NonDiscoverableDeviceRegistrationLib/NonDiscoverableDeviceRegistrationLib.inf

[LibraryClasses.common.SEC]
  PcdLib|MdePkg/Library/BasePcdLibNull/BasePcdLibNull.inf
  BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
  PlatformPeiLib|ArmPlatformPkg/PlatformPei/PlatformPeiLib.inf
  ExtractGuidedSectionLib|EmbeddedPkg/Library/PrePiExtractGuidedSectionLib/PrePiExtractGuidedSectionLib.inf
  LzmaDecompressLib|MdeModulePkg/Library/LzmaCustomDecompressLib/LzmaCustomDecompressLib.inf
  PrePiLib|EmbeddedPkg/Library/PrePiLib/PrePiLib.inf
  HobLib|EmbeddedPkg/Library/PrePiHobLib/PrePiHobLib.inf
  PrePiHobListPointerLib|ArmPlatformPkg/Library/PrePiHobListPointerLib/PrePiHobListPointerLib.inf
  MemoryAllocationLib|EmbeddedPkg/Library/PrePiMemoryAllocationLib/PrePiMemoryAllocationLib.inf
  MemoryInitPeiLib|NintendoSwitchPkg/Library/MemoryInitPeiLib/MemoryInitPeiLib.inf

[LibraryClasses.common.DXE_CORE]
  DxeCoreEntryPoint|MdePkg/Library/DxeCoreEntryPoint/DxeCoreEntryPoint.inf
  ExtractGuidedSectionLib|MdePkg/Library/DxeExtractGuidedSectionLib/DxeExtractGuidedSectionLib.inf
  HobLib|MdePkg/Library/DxeCoreHobLib/DxeCoreHobLib.inf
  MemoryAllocationLib|MdeModulePkg/Library/DxeCoreMemoryAllocationLib/DxeCoreMemoryAllocationLib.inf
  PerformanceLib|MdeModulePkg/Library/DxeCorePerformanceLib/DxeCorePerformanceLib.inf
  ReportStatusCodeLib|MdeModulePkg/Library/DxeReportStatusCodeLib/DxeReportStatusCodeLib.inf
  UefiDecompressLib|MdePkg/Library/BaseUefiDecompressLib/BaseUefiDecompressLib.inf
  
[LibraryClasses.common.DXE_DRIVER]
  MemoryAllocationLib|MdePkg/Library/UefiMemoryAllocationLib/UefiMemoryAllocationLib.inf
  ReportStatusCodeLib|MdeModulePkg/Library/DxeReportStatusCodeLib/DxeReportStatusCodeLib.inf
  PerformanceLib|MdeModulePkg/Library/DxePerformanceLib/DxePerformanceLib.inf
  SecurityManagementLib|MdeModulePkg/Library/DxeSecurityManagementLib/DxeSecurityManagementLib.inf

[LibraryClasses.common.UEFI_APPLICATION]
  MemoryAllocationLib|MdePkg/Library/UefiMemoryAllocationLib/UefiMemoryAllocationLib.inf
  ReportStatusCodeLib|MdeModulePkg/Library/DxeReportStatusCodeLib/DxeReportStatusCodeLib.inf
  UefiDecompressLib|MdePkg/Library/BaseUefiDecompressLib/BaseUefiTianoCustomDecompressLib.inf
  PerformanceLib|MdeModulePkg/Library/DxePerformanceLib/DxePerformanceLib.inf
  HiiLib|MdeModulePkg/Library/UefiHiiLib/UefiHiiLib.inf
  ShellLib|ShellPkg/Library/UefiShellLib/UefiShellLib.inf
  FileHandleLib|MdePkg/Library/UefiFileHandleLib/UefiFileHandleLib.inf
  ExtractGuidedSectionLib|MdePkg/Library/DxeExtractGuidedSectionLib/DxeExtractGuidedSectionLib.inf

[LibraryClasses.common.UEFI_DRIVER]
  ReportStatusCodeLib|MdeModulePkg/Library/DxeReportStatusCodeLib/DxeReportStatusCodeLib.inf
  UefiDecompressLib|MdePkg/Library/BaseUefiDecompressLib/BaseUefiTianoCustomDecompressLib.inf
  ExtractGuidedSectionLib|MdePkg/Library/DxeExtractGuidedSectionLib/DxeExtractGuidedSectionLib.inf
  PerformanceLib|MdeModulePkg/Library/DxePerformanceLib/DxePerformanceLib.inf
  MemoryAllocationLib|MdePkg/Library/UefiMemoryAllocationLib/UefiMemoryAllocationLib.inf
  UefiScsiLib|MdePkg/Library/UefiScsiLib/UefiScsiLib.inf
  ExtractGuidedSectionLib|MdePkg/Library/DxeExtractGuidedSectionLib/DxeExtractGuidedSectionLib.inf

[LibraryClasses.common.DXE_RUNTIME_DRIVER]
  ArmSmcLib|ArmPkg/Library/ArmSmcLib/ArmSmcLib.inf
  HobLib|MdePkg/Library/DxeHobLib/DxeHobLib.inf
  MemoryAllocationLib|MdePkg/Library/UefiMemoryAllocationLib/UefiMemoryAllocationLib.inf
  ReportStatusCodeLib|MdeModulePkg/Library/DxeReportStatusCodeLib/DxeReportStatusCodeLib.inf
  CapsuleLib|MdeModulePkg/Library/DxeCapsuleLibNull/DxeCapsuleLibNull.inf
  ExtractGuidedSectionLib|MdePkg/Library/DxeExtractGuidedSectionLib/DxeExtractGuidedSectionLib.inf
  VariablePolicyLib|MdeModulePkg/Library/VariablePolicyLib/VariablePolicyLibRuntimeDxe.inf


################################################################################
#
# Pcd Section - list of all EDK II PCD Entries defined by this Platform
#
################################################################################

[PcdsFeatureFlag.common]
  gEfiMdeModulePkgTokenSpaceGuid.PcdConOutGopSupport|TRUE
  gEfiMdeModulePkgTokenSpaceGuid.PcdConOutUgaSupport|FALSE
  # Use the Vector Table location in CpuDxe. We will not copy the Vector Table at PcdCpuVectorBaseAddress
  gArmTokenSpaceGuid.PcdRelocateVectorTable|FALSE

[PcdsFixedAtBuild.common]
  gArmPlatformTokenSpaceGuid.PcdCoreCount|4
  gArmTokenSpaceGuid.PcdVFPEnabled|1

!ifdef SWITCH_FAN_DUTY
  !if ($(SWITCH_FAN_DUTY) < 1) OR ($(SWITCH_FAN_DUTY) > 235)
    !error "SWITCH_FAN_DUTY must be 1..235 (hekate's scale, 235 = full speed); leave it undefined for no fan control"
  !endif
  gNintendoSwitchPkgTokenSpaceGuid.PcdSwitchFanDuty|$(SWITCH_FAN_DUTY)
!endif

  gEfiMdeModulePkgTokenSpaceGuid.PcdMaxVariableSize|0x2000
  gEfiMdeModulePkgTokenSpaceGuid.PcdMaxAuthVariableSize|0x2800

  # An assumption here, according to readelf -a bl31.elf
  gArmTokenSpaceGuid.PcdSystemMemoryBase|0x80000000
  # Sounds like a pretty safe memory configuration:
  gArmTokenSpaceGuid.PcdSystemMemorySize|0xf0000000

  # Manually set the stack
  # Size of the region used by UEFI in permanent memory (Reserved 128MB)
  gEmbeddedTokenSpaceGuid.PcdPrePiStackSize|0x00040000      # 64K stack
  gArmPlatformTokenSpaceGuid.PcdCPUCorePrimaryStackSize|0x40000
  gArmPlatformTokenSpaceGuid.PcdSystemMemoryUefiRegionSize|0x10000000

  ## Default Terminal Type
  ## 0-PCANSI, 1-VT100, 2-VT00+, 3-UTF8, 4-TTYTERM
  gEfiMdePkgTokenSpaceGuid.PcdDefaultTerminalType|4

  gEfiMdeModulePkgTokenSpaceGuid.PcdBootManagerMenuFile|{ 0x21, 0xaa, 0x2c, 0x46, 0x14, 0x76, 0x03, 0x45, 0x83, 0x6e, 0x8a, 0xb6, 0xf4, 0x66, 0x23, 0x31 }
  gEfiMdePkgTokenSpaceGuid.PcdPlatformBootTimeOut|3

  gEfiMdeModulePkgTokenSpaceGuid.PcdFirmwareVendor|L"Nintendo Switch AArch64 UEFI"
  # According to TRM
  # This no longer presents. Just know it is sufficient.
  # gEmbeddedTokenSpaceGuid.PcdPrePiCpuMemorySize|34
  gEmbeddedTokenSpaceGuid.PcdPrePiCpuIoSize|16

  # ARM platforms usually have fixed memory
  gEfiMdeModulePkgTokenSpaceGuid.PcdResetOnMemoryTypeInformationChange|FALSE
  gEmbeddedTokenSpaceGuid.PcdMemoryTypeEfiACPIReclaimMemory|0
  gEmbeddedTokenSpaceGuid.PcdMemoryTypeEfiACPIMemoryNVS|0
  gEmbeddedTokenSpaceGuid.PcdMemoryTypeEfiReservedMemoryType|0
  gEmbeddedTokenSpaceGuid.PcdMemoryTypeEfiRuntimeServicesData|300
  gEmbeddedTokenSpaceGuid.PcdMemoryTypeEfiRuntimeServicesCode|150
  gEmbeddedTokenSpaceGuid.PcdMemoryTypeEfiBootServicesCode|1000
  gEmbeddedTokenSpaceGuid.PcdMemoryTypeEfiBootServicesData|12000
  gEmbeddedTokenSpaceGuid.PcdMemoryTypeEfiLoaderCode|20
  gEmbeddedTokenSpaceGuid.PcdMemoryTypeEfiLoaderData|0

  # More ACPI
  gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultOemId|"NVIDIA"
  gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultOemTableId|0x4f444e45544e494e
  gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultOemRevision|0x00000001
  gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultCreatorId|0x55424D49
  gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultCreatorRevision|0x00000001
  # ACPI predates the AARCH64 architecture by 5 versions, so
  # we only target OSes that support ACPI v5.0 or later
  gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiExposedTableVersions|0x20

  ## If TRUE, Graphics Output Protocol will be installed on virtual handle created by ConsplitterDxe.
  #  It could be set FALSE to save size.
  gEfiMdeModulePkgTokenSpaceGuid.PcdConOutGopSupport|TRUE
  gEfiMdeModulePkgTokenSpaceGuid.PcdConOutUgaSupport|FALSE

  # Debug Configuration
  gEfiMdePkgTokenSpaceGuid.PcdDebugPropertyMask|0x2f
  gEfiMdePkgTokenSpaceGuid.PcdDebugPrintErrorLevel|0x800fee0f
  gEfiMdePkgTokenSpaceGuid.PcdReportStatusCodePropertyMask|0x07

  # Interrupt Controller (arch/arm64/boot/dts/nvidia/tegra210.dtsi)
  gEmbeddedTokenSpaceGuid.PcdInterruptBaseAddress|0x50041000
  gArmTokenSpaceGuid.PcdGicDistributorBase|0x50041000
  gArmTokenSpaceGuid.PcdGicInterruptInterfaceBase|0x50042000

  # What the hell is that
  # So Tegra210 has several timer complex?
  gArmTokenSpaceGuid.PcdArmArchTimerSecIntrNum|29
  gArmTokenSpaceGuid.PcdArmArchTimerIntrNum|30
  gArmTokenSpaceGuid.PcdArmArchTimerHypIntrNum|26
  gArmTokenSpaceGuid.PcdArmArchTimerVirtIntrNum|27

  # Core configs
  gArmTokenSpaceGuid.PcdArmPrimaryCore|0
  gArmTokenSpaceGuid.PcdArmPrimaryCoreMask|0xf03
  gArmTokenSpaceGuid.PcdArmArchTimerFreqInHz|19200000

  # Performance
  gEfiMdePkgTokenSpaceGuid.PcdPerformanceLibraryPropertyMask|1

  # Version Info
  gEfiMdeModulePkgTokenSpaceGuid.PcdFirmwareVendor|L"Little Moe, LLC."
  gEfiMdeModulePkgTokenSpaceGuid.PcdFirmwareVersionString|L"0.01"
  gNintendoSwitchPkgTokenSpaceGuid.PcdSmbiosProcessorModel|"NVIDIA Tegra X1"
!ifdef SWITCH_LITE_TOUCH
  gNintendoSwitchPkgTokenSpaceGuid.PcdSmbiosSystemModel|"Nintendo Switch Lite (HDH-001)"
  gNintendoSwitchPkgTokenSpaceGuid.PcdSmbiosSystemRetailModel|"HDH-001"
!else
  gNintendoSwitchPkgTokenSpaceGuid.PcdSmbiosSystemModel|"Nintendo Switch (HAC-001)"
  gNintendoSwitchPkgTokenSpaceGuid.PcdSmbiosSystemRetailModel|"HAC-001"
!endif

  # Display
  # Simple FrameBuffer
!ifdef SWITCH_HEKATE
  # hekate IPL framebuffer: bdk/memory_map.h IPL_FB_ADDRESS. Window A, pitch-linear,
  # B8G8R8A8, 720x1280, LINE_STRIDE = 720*4 (bdk/display/di.inl _di_winA_pitch).
  gNintendoSwitchPkgTokenSpaceGuid.PcdMipiFrameBufferAddress|0xF5A00000
!else
  gNintendoSwitchPkgTokenSpaceGuid.PcdMipiFrameBufferAddress|0xdfb80000
!endif
  gNintendoSwitchPkgTokenSpaceGuid.PcdMipiFrameBufferWidth|720
  gNintendoSwitchPkgTokenSpaceGuid.PcdMipiFrameBufferHeight|1280
  gNintendoSwitchPkgTokenSpaceGuid.PcdMipiFrameBufferPixelBpp|32

  # TrustZone carveout, 14MB below slot 1 top
  gNintendoSwitchPkgTokenSpaceGuid.PcdTrustZoneCarveoutSize|0xe00000

  #
  # Make VariableRuntimeDxe work at emulated non-volatile variable mode.
  #
  gEfiMdeModulePkgTokenSpaceGuid.PcdEmuVariableNvModeEnable|TRUE

  # 16550 Serial (UARTB, Right-side Joy-Con)
  # It is sending garbages now, we comment it out right now
  # gEfiMdeModulePkgTokenSpaceGuid.PcdSerialDetectCable|FALSE
  # gEfiMdeModulePkgTokenSpaceGuid.PcdSerialUseMmio|TRUE
  # gEfiMdeModulePkgTokenSpaceGuid.PcdSerialUseHardwareFlowControl|FALSE
  # gEfiMdeModulePkgTokenSpaceGuid.PcdSerialBaudRate|115200
  # gEfiMdeModulePkgTokenSpaceGuid.PcdSerialClockRate|1843000
  # gEfiMdeModulePkgTokenSpaceGuid.PcdSerialRegisterBase|0x70006040
  # gEfiMdeModulePkgTokenSpaceGuid.PcdSerialRegisterStride|4
  # gEfiMdeModulePkgTokenSpaceGuid.PcdSerialLineControl|0x03
  # gEfiMdeModulePkgTokenSpaceGuid.PcdSerialFifoControl|0x07
  # gEfiMdeModulePkgTokenSpaceGuid.PcdSerialRegisterAccessWidth|8

[Components.common]
  NintendoSwitchPkg/LiteSdTest/LiteSdTest.inf
  # PEI/SEC
  ArmPlatformPkg/PrePi/PeiUniCore.inf

  # DXE
  MdeModulePkg/Core/Dxe/DxeMain.inf {
    <LibraryClasses>
!ifdef SWITCH_PERF
    PerformanceLib|MdeModulePkg/Library/DxeCorePerformanceLib/DxeCorePerformanceLib.inf
!endif
    NULL|MdeModulePkg/Library/DxeCrc32GuidedSectionExtractLib/DxeCrc32GuidedSectionExtractLib.inf
    NULL|MdeModulePkg/Library/LzmaCustomDecompressLib/LzmaCustomDecompressLib.inf
  }

  # PCD Database
  MdeModulePkg/Universal/PCD/Dxe/Pcd.inf {
    <LibraryClasses>
    PcdLib|MdePkg/Library/BasePcdLibNull/BasePcdLibNull.inf
  }

  # Runtime Services
  MdeModulePkg/Core/RuntimeDxe/RuntimeDxe.inf
  MdeModulePkg/Universal/CapsuleRuntimeDxe/CapsuleRuntimeDxe.inf
  MdeModulePkg/Universal/MonotonicCounterRuntimeDxe/MonotonicCounterRuntimeDxe.inf
  MdeModulePkg/Universal/Variable/RuntimeDxe/VariableRuntimeDxe.inf
  EmbeddedPkg/ResetRuntimeDxe/ResetRuntimeDxe.inf
  EmbeddedPkg/MetronomeDxe/MetronomeDxe.inf
  EmbeddedPkg/RealTimeClockRuntimeDxe/RealTimeClockRuntimeDxe.inf {
    <LibraryClasses>
!ifdef SWITCH_RTC
      # Real clock: MAX77620 PMIC RTC (I2C5), read once at boot, soft clock afterwards. Falls back
      # to the virtual (build date + uptime) clock if the RTC is unreadable.
      RealTimeClockLib|NintendoSwitchPkg/Library/Max77620RealTimeClockLib/Max77620RealTimeClockLib.inf
!else
      RealTimeClockLib|NintendoSwitchPkg/Library/VirtualRealTimeClockLib/VirtualRealTimeClockLib.inf
!endif
  }

  # Security Stub
  MdeModulePkg/Universal/SecurityStubDxe/SecurityStubDxe.inf

  # CPU Services
  ArmPkg/Drivers/CpuDxe/CpuDxe.inf
  ArmPkg/Drivers/TimerDxe/TimerDxe.inf
  ArmPkg/Drivers/ArmGic/ArmGicDxe.inf
  MdeModulePkg/Universal/WatchdogTimerDxe/WatchdogTimer.inf

  # Display
  NintendoSwitchPkg/Drivers/SimpleFbDxe/SimpleFbDxe.inf {
!ifdef SWITCH_FB_ROTATE
    <BuildOptions>
      GCC:*_*_AARCH64_CC_FLAGS = -DSWITCH_FB_ROTATE=$(SWITCH_FB_ROTATE)
!endif
  }

  # SMBIOS
  NintendoSwitchPkg/Drivers/SmBiosTableDxe/SmBiosTableDxe.inf

  # ACPI
  MdeModulePkg/Universal/Acpi/AcpiTableDxe/AcpiTableDxe.inf
  MdeModulePkg/Universal/Acpi/AcpiPlatformDxe/AcpiPlatformDxe.inf
  MdeModulePkg/Universal/Acpi/BootGraphicsResourceTableDxe/BootGraphicsResourceTableDxe.inf
!ifdef SWITCH_JOYCON
  NintendoSwitchPkg/AcpiTables/AcpiTablesJoyCon.inf
!else
  NintendoSwitchPkg/AcpiTables/AcpiTables.inf
!endif

  # Drivers
  NintendoSwitchPkg/Drivers/SidebandButtonDxe/SidebandButtonDxe.inf
  NintendoSwitchPkg/Drivers/ClockManagementDxe/ClockManagementDxe.inf {
    <BuildOptions>
      GCC:*_*_AARCH64_CC_FLAGS = $(DOCK_DISPLAY_FLAGS)
  }
  NintendoSwitchPkg/Drivers/PmicDxe/PmicDxe.inf
!ifdef SWITCH_LITE_BLUETOOTH
  NintendoSwitchPkg/Drivers/UsbPowerAuditDxe/LiteBluetooth.inf
!endif
!ifdef SWITCH_LITE_XUSB
  NintendoSwitchPkg/Drivers/UsbPowerAuditDxe/LiteUsbPrepare.inf
!endif
!ifdef SWITCH_B01_USB
  NintendoSwitchPkg/Drivers/UsbPowerAuditDxe/B01UsbPrepare.inf
!endif
!ifdef SWITCH_LITE_AUDIO
  NintendoSwitchPkg/Drivers/UsbPowerAuditDxe/LiteAudio.inf
!endif
!ifdef SWITCH_B01_AUDIO
  NintendoSwitchPkg/Drivers/UsbPowerAuditDxe/B01Audio.inf
!endif
!ifdef SWITCH_LITE_PERFORMANCE
  NintendoSwitchPkg/Drivers/ClockManagementDxe/t214/LitePerformanceDxe.inf
!endif
!ifdef SWITCH_LITE_RESET
  NintendoSwitchPkg/Drivers/PmicDxe/t214/LiteResetDxe.inf
!endif
!ifdef SWITCH_SD_FAST
  NintendoSwitchPkg/Drivers/SdMmcDxe/SdMmcDxe.inf {
    <BuildOptions>
      GCC:*_*_AARCH64_CC_FLAGS = -DSWITCH_SD_FAST=1
  }
!else
  NintendoSwitchPkg/Drivers/SdMmcDxe/SdMmcDxe.inf
!endif
  NintendoSwitchPkg/Drivers/PinMuxDxe/PinMuxDxe.inf
  NintendoSwitchPkg/Drivers/TouchPanelDxe/TouchPanelDxe.inf
!ifndef SWITCH_WOA
!ifdef SWITCH_IOWA_GPU
  NintendoSwitchPkg/Drivers/FanDxe/B01GpuFanPower.inf
!endif
!ifdef SWITCH_OLED_GPU
  NintendoSwitchPkg/Drivers/FanDxe/B01GpuFanPower.inf
!endif
!ifndef SWITCH_IOWA_GPU
!ifndef SWITCH_OLED_GPU
!ifdef SWITCH_FAN_DUTY
!ifdef SWITCH_LITE_FAN
  NintendoSwitchPkg/Drivers/FanDxe/LiteFanPower.inf
!else
  NintendoSwitchPkg/Drivers/FanDxe/FanDxe.inf
!endif
!endif
!endif
!endif
  NintendoSwitchPkg/Drivers/EhciPciEmulationDxe/PciEmulation.inf
!endif
  MdeModulePkg/Bus/Pci/NonDiscoverablePciDeviceDxe/NonDiscoverablePciDeviceDxe.inf {
    <LibraryClasses>
      # BaseMemoryLibOptDxe's ZeroMem/SetMem use DC ZVA, which raises an alignment fault on the
      # non-cacheable DMA buffers that NonCoherentDmaLib hands out. Use the plain C implementation.
      BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
    <BuildOptions>
      # The EHCI/DMA buffers are non-cacheable (Device) memory: an unaligned access there faults
      # (ESR 0x96000061). Stop GCC from merging/inlining stores into unaligned 8/16-byte accesses.
      GCC:*_*_AARCH64_CC_FLAGS = -mstrict-align
  }
!ifdef SWITCH_WOA
  # Board bring-up plus TianoCore xHCI first; USB1 EHCI is activated only on xHCI failure.
  NintendoSwitchPkg/Drivers/UsbPowerAuditDxe/UsbPowerAudit.inf {
!ifdef SWITCH_FAST_INIT
    <BuildOptions>
      # build.sh --fast-init: start the board bring-up 0.5 s after load instead of 10 s (UsbPowerAudit.c)
      GCC:*_*_AARCH64_CC_FLAGS = -DSWITCH_FAST_INIT=1
!endif
  }
  NintendoSwitchPkg/Drivers/XhciDxeTegra/XhciDxeTegra.inf {
    <LibraryClasses>
      BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
    <BuildOptions>
      GCC:*_*_AARCH64_CC_FLAGS = -mstrict-align
  }
  NintendoSwitchPkg/Drivers/EhciPciEmulationDxe/PciEmulation.inf {
    <BuildOptions>
      GCC:*_*_AARCH64_CC_FLAGS = -DSWITCH_WOA=1
  }
  NintendoSwitchPkg/Drivers/EhciDxeTegra/EhciDxeTegra.inf {
    <LibraryClasses>
      BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
    <BuildOptions>
      GCC:*_*_AARCH64_CC_FLAGS = -mstrict-align
  }
!else
  MdeModulePkg/Bus/Pci/EhciDxe/EhciDxe.inf {
    <LibraryClasses>
      # BaseMemoryLibOptDxe's ZeroMem/SetMem use DC ZVA, which raises an alignment fault on the
      # non-cacheable DMA buffers that NonCoherentDmaLib hands out. Use the plain C implementation.
      BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
    <PcdsFixedAtBuild>
      gEfiMdePkgTokenSpaceGuid.PcdDebugPrintErrorLevel|0x800fffff
  }
  NintendoSwitchPkg/Drivers/EhciDxeTegra/EhciDxeTegra.inf {
    <LibraryClasses>
      # BaseMemoryLibOptDxe's ZeroMem/SetMem use DC ZVA, which raises an alignment fault on the
      # non-cacheable DMA buffers that NonCoherentDmaLib hands out. Use the plain C implementation.
      BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
    <PcdsFixedAtBuild>
      gEfiMdePkgTokenSpaceGuid.PcdDebugPrintErrorLevel|0x800fffff
    <BuildOptions>
      # The EHCI/DMA buffers are non-cacheable (Device) memory: an unaligned access there faults
      # (ESR 0x96000061). Stop GCC from merging/inlining stores into unaligned 8/16-byte accesses.
      GCC:*_*_AARCH64_CC_FLAGS = -mstrict-align
  }
!endif
  MdeModulePkg/Bus/Usb/UsbBusDxe/UsbBusDxe.inf {
    <LibraryClasses>
      # Same reason as EhciDxe: avoid DC ZVA (BaseMemoryLibOptDxe) near non-cacheable USB buffers.
      BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
  }
  MdeModulePkg/Bus/Usb/UsbMassStorageDxe/UsbMassStorageDxe.inf {
    <LibraryClasses>
      # Same reason as EhciDxe: avoid DC ZVA (BaseMemoryLibOptDxe) near non-cacheable USB buffers.
      BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
  }
  MdeModulePkg/Bus/Usb/UsbKbDxe/UsbKbDxe.inf {
    <LibraryClasses>
      BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
  }
  # USB mouse pointer is always present; the cursor driver idles at 250 ms without a mouse.
  MdeModulePkg/Bus/Usb/UsbMouseDxe/UsbMouseDxe.inf {
    <LibraryClasses>
      BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
  }
  NintendoSwitchPkg/Drivers/MouseCursorDxe/MouseCursorDxe.inf
!ifdef SWITCH_EXT
  MdeModulePkg/Universal/Disk/RamDiskDxe/RamDiskDxe.inf
!endif
!ifdef SWITCH_WINSPY
  NintendoSwitchPkg/Drivers/WinbootSpyDxe/WinbootSpyDxe.inf
!endif
!ifdef SWITCH_ACPI_SD_AUTO
  NintendoSwitchPkg/Drivers/SdAutoDxe/SdAutoDxe.inf
!endif
!ifdef SWITCH_FSDRV
  # Read-only non-FAT file systems (pbatard/EfiFs v1.12 + GRUB 2.14, GPLv3): NTFS/exFAT (Windows),
  # ext2/3/4/XFS/Btrfs (Linux), F2FS/EROFS/ext4 (Android). Needs EfiFsPkg (see README.fsdrv).
  EfiFsPkg/EfiFsPkg/Ntfs.inf
  EfiFsPkg/EfiFsPkg/ExFat.inf
  EfiFsPkg/EfiFsPkg/Ext2.inf
  EfiFsPkg/EfiFsPkg/Xfs.inf
  EfiFsPkg/EfiFsPkg/Btrfs.inf
  EfiFsPkg/EfiFsPkg/F2fs.inf
  EfiFsPkg/EfiFsPkg/EroFs.inf
!endif
!ifdef SWITCH_NET
  # USB Ethernet adapters (CDC-ECM, CDC-NCM, RNDIS) + the UEFI IPv4 stack, so ifconfig / ping / tftp work.
  MdeModulePkg/Bus/Usb/UsbNetwork/NetworkCommon/NetworkCommon.inf {
    <LibraryClasses>
      BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
  }
  MdeModulePkg/Bus/Usb/UsbNetwork/UsbCdcEcm/UsbCdcEcm.inf {
    <LibraryClasses>
      BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
  }
  MdeModulePkg/Bus/Usb/UsbNetwork/UsbCdcNcm/UsbCdcNcm.inf {
    <LibraryClasses>
      BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
  }
  MdeModulePkg/Bus/Usb/UsbNetwork/UsbRndis/UsbRndis.inf {
    <LibraryClasses>
      BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
  }
  NetworkPkg/DpcDxe/DpcDxe.inf
  NetworkPkg/MnpDxe/MnpDxe.inf
  NetworkPkg/ArpDxe/ArpDxe.inf
  NetworkPkg/Ip4Dxe/Ip4Dxe.inf
  NetworkPkg/Udp4Dxe/Udp4Dxe.inf
  NetworkPkg/Dhcp4Dxe/Dhcp4Dxe.inf
  NetworkPkg/Mtftp4Dxe/Mtftp4Dxe.inf
  ShellPkg/DynamicCommand/TftpDynamicCommand/TftpDynamicCommand.inf {
    <LibraryClasses>
      ShellLib|ShellPkg/Library/UefiShellLib/UefiShellLib.inf
      FileHandleLib|MdePkg/Library/UefiFileHandleLib/UefiFileHandleLib.inf
      SortLib|MdeModulePkg/Library/UefiSortLib/UefiSortLib.inf
      HandleParsingLib|ShellPkg/Library/UefiHandleParsingLib/UefiHandleParsingLib.inf
      PrintLib|MdePkg/Library/BasePrintLib/BasePrintLib.inf
    <PcdsFixedAtBuild>
      gEfiShellPkgTokenSpaceGuid.PcdShellLibAutoInitialize|FALSE
  }
!endif
!ifdef SWITCH_BOARD_MARIKO
  !ifdef SWITCH_HEKATE
    # The Hekate build supplies the Iowa board selector to the shell app.
    NintendoSwitchPkg/Drivers/GpuHandoffApp/GpuHandoffApp.inf
  !endif
!endif
!ifdef SWITCH_ERISTA_GPU
  # GM20B hand-off check/restore tool for the UEFI Shell (not in the FDF; copy GpuHandoff.efi to the SD card).
  NintendoSwitchPkg/Drivers/GpuHandoffApp/GpuHandoffApp.inf
!endif
!ifdef SWITCH_LITE_GPU
  # GM20B hand-off check/restore tool for the UEFI Shell (not in the FDF; copy GpuHandoff.efi to the SD card).
  NintendoSwitchPkg/Drivers/GpuHandoffApp/GpuHandoffApp.inf
!endif
!ifdef SWITCH_OLED_GPU
  # GM20B hand-off check/restore tool for the UEFI Shell (not in the FDF; copy GpuHandoff.efi to the SD card).
  NintendoSwitchPkg/Drivers/GpuHandoffApp/GpuHandoffApp.inf
!endif
!ifdef SWITCH_XUSB
  # DRAFT: Tegra210 XUSB (xHCI / USB 3.0) bring-up experiment. Shell app only; not in the FDF (copy XusbInit.efi to the SD card).
  NintendoSwitchPkg/Drivers/XusbInitApp/XusbInit.inf {
    <LibraryClasses>
      ShellLib|ShellPkg/Library/UefiShellLib/UefiShellLib.inf
      HandleParsingLib|ShellPkg/Library/UefiHandleParsingLib/UefiHandleParsingLib.inf
    <PcdsFixedAtBuild>
      gEfiShellPkgTokenSpaceGuid.PcdShellLibAutoInitialize|TRUE
  }
  # Same code as a built-in shell command `xusbinit` (lives in the FV, so bl33.bin alone is enough).
  NintendoSwitchPkg/Drivers/XusbInitApp/XusbInitCmd.inf {
    <LibraryClasses>
      ShellLib|ShellPkg/Library/UefiShellLib/UefiShellLib.inf
      FileHandleLib|MdePkg/Library/UefiFileHandleLib/UefiFileHandleLib.inf
      SortLib|MdeModulePkg/Library/UefiSortLib/UefiSortLib.inf
      PrintLib|MdePkg/Library/BasePrintLib/BasePrintLib.inf
      HandleParsingLib|ShellPkg/Library/UefiHandleParsingLib/UefiHandleParsingLib.inf
    <PcdsFixedAtBuild>
      gEfiShellPkgTokenSpaceGuid.PcdShellLibAutoInitialize|FALSE
  }
!endif
!ifdef SWITCH_WIFIBT
  # DRAFT: BCM4356 Bluetooth (UART-D HCI) + Wi-Fi (PCIe x1, brcmfmac-style firmware boot) bring-up, built-in shell command `wifibt`.
  NintendoSwitchPkg/Drivers/WifiBtApp/WifiBtCmd.inf {
    <LibraryClasses>
      DmaLib|EmbeddedPkg/Library/NonCoherentDmaLib/NonCoherentDmaLib.inf
      ShellLib|ShellPkg/Library/UefiShellLib/UefiShellLib.inf
      FileHandleLib|MdePkg/Library/UefiFileHandleLib/UefiFileHandleLib.inf
      SortLib|MdeModulePkg/Library/UefiSortLib/UefiSortLib.inf
      PrintLib|MdePkg/Library/BasePrintLib/BasePrintLib.inf
      HandleParsingLib|ShellPkg/Library/UefiHandleParsingLib/UefiHandleParsingLib.inf
      BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
    <PcdsFixedAtBuild>
      gEfiShellPkgTokenSpaceGuid.PcdShellLibAutoInitialize|FALSE
      gEmbeddedTokenSpaceGuid.PcdDmaDeviceLimit|0xFFFFFFFF
    <BuildOptions>
      GCC:*_*_AARCH64_CC_FLAGS = -mstrict-align
  }
!endif
!ifdef SWITCH_WIFI_PROBE
  # Standalone automatic PCIe/firmware/passive-scan diagnostic, loaded from WINARM.
  NintendoSwitchPkg/Drivers/WifiBtApp/WifiProbe.inf {
    <LibraryClasses>
      DmaLib|EmbeddedPkg/Library/NonCoherentDmaLib/NonCoherentDmaLib.inf
      ShellLib|ShellPkg/Library/UefiShellLib/UefiShellLib.inf
      FileHandleLib|MdePkg/Library/UefiFileHandleLib/UefiFileHandleLib.inf
      SortLib|MdeModulePkg/Library/UefiSortLib/UefiSortLib.inf
      PrintLib|MdePkg/Library/BasePrintLib/BasePrintLib.inf
      HandleParsingLib|ShellPkg/Library/UefiHandleParsingLib/UefiHandleParsingLib.inf
      BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
    <PcdsFixedAtBuild>
      gEfiShellPkgTokenSpaceGuid.PcdShellLibAutoInitialize|FALSE
      gEmbeddedTokenSpaceGuid.PcdDmaDeviceLimit|0xFFFFFFFF
    <BuildOptions>
      GCC:*_*_AARCH64_CC_FLAGS = -mstrict-align -DWIFI_AUTO_PROBE=1
  }
!endif
!ifdef SWITCH_WIFI_RUNTIME
  # Board preparation only. Windows owns firmware download and runtime DMA.
  NintendoSwitchPkg/Drivers/WifiBtApp/WifiPrepare.inf {
    <LibraryClasses>
      DmaLib|EmbeddedPkg/Library/NonCoherentDmaLib/NonCoherentDmaLib.inf
      ShellLib|ShellPkg/Library/UefiShellLib/UefiShellLib.inf
      FileHandleLib|MdePkg/Library/UefiFileHandleLib/UefiFileHandleLib.inf
      SortLib|MdeModulePkg/Library/UefiSortLib/UefiSortLib.inf
      PrintLib|MdePkg/Library/BasePrintLib/BasePrintLib.inf
      HandleParsingLib|ShellPkg/Library/UefiHandleParsingLib/UefiHandleParsingLib.inf
      BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
    <PcdsFixedAtBuild>
      gEfiShellPkgTokenSpaceGuid.PcdShellLibAutoInitialize|FALSE
      gEmbeddedTokenSpaceGuid.PcdDmaDeviceLimit|0xFFFFFFFF
    <BuildOptions>
      GCC:*_*_AARCH64_CC_FLAGS = -mstrict-align -DWIFI_AUTO_PROBE=1 -DWIFI_PREPARE=1
  }
!endif
!ifdef SWITCH_WIFI_ERISTA
  # T210 Erista Wi-Fi hand-off is opt-in and remains unverified on hardware.
  NintendoSwitchPkg/Drivers/WifiBtApp/WifiPrepare.inf {
    <LibraryClasses>
      DmaLib|EmbeddedPkg/Library/NonCoherentDmaLib/NonCoherentDmaLib.inf
      ShellLib|ShellPkg/Library/UefiShellLib/UefiShellLib.inf
      FileHandleLib|MdePkg/Library/UefiFileHandleLib/UefiFileHandleLib.inf
      SortLib|MdeModulePkg/Library/UefiSortLib/UefiSortLib.inf
      PrintLib|MdePkg/Library/BasePrintLib/BasePrintLib.inf
      HandleParsingLib|ShellPkg/Library/UefiHandleParsingLib/UefiHandleParsingLib.inf
      BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
    <PcdsFixedAtBuild>
      gEfiShellPkgTokenSpaceGuid.PcdShellLibAutoInitialize|FALSE
      gEmbeddedTokenSpaceGuid.PcdDmaDeviceLimit|0xFFFFFFFF
    <BuildOptions>
      GCC:*_*_AARCH64_CC_FLAGS = -mstrict-align -DWIFI_AUTO_PROBE=1 -DWIFI_PREPARE=1 -DSWITCH_WIFI_ERISTA=1
  }
!endif
!ifdef SWITCH_PERF
  # `dp` (display performance): needs the core performance log (see DxeMain below).
  ShellPkg/DynamicCommand/DpDynamicCommand/DpDynamicCommand.inf {
    <LibraryClasses>
      ShellLib|ShellPkg/Library/UefiShellLib/UefiShellLib.inf
      FileHandleLib|MdePkg/Library/UefiFileHandleLib/UefiFileHandleLib.inf
      SortLib|MdeModulePkg/Library/UefiSortLib/UefiSortLib.inf
      HandleParsingLib|ShellPkg/Library/UefiHandleParsingLib/UefiHandleParsingLib.inf
      PrintLib|MdePkg/Library/BasePrintLib/BasePrintLib.inf
    <PcdsFixedAtBuild>
      gEfiShellPkgTokenSpaceGuid.PcdShellLibAutoInitialize|FALSE
  }
!endif

  # Serial
  MdeModulePkg/Universal/SerialDxe/SerialDxe.inf
  MdeModulePkg/Universal/Console/TerminalDxe/TerminalDxe.inf

  # BDS
  MdeModulePkg/Universal/PrintDxe/PrintDxe.inf
  MdeModulePkg/Universal/Console/ConPlatformDxe/ConPlatformDxe.inf
  MdeModulePkg/Universal/Console/ConSplitterDxe/ConSplitterDxe.inf
  MdeModulePkg/Universal/Console/GraphicsConsoleDxe/GraphicsConsoleDxe.inf
  MdeModulePkg/Universal/DevicePathDxe/DevicePathDxe.inf
  MdeModulePkg/Universal/HiiDatabaseDxe/HiiDatabaseDxe.inf
  MdeModulePkg/Universal/SmbiosDxe/SmbiosDxe.inf
  MdeModulePkg/Universal/DisplayEngineDxe/DisplayEngineDxe.inf
  MdeModulePkg/Universal/SetupBrowserDxe/SetupBrowserDxe.inf
  MdeModulePkg/Universal/DriverHealthManagerDxe/DriverHealthManagerDxe.inf
  MdeModulePkg/Universal/BdsDxe/BdsDxe.inf
  MdeModulePkg/Application/UiApp/UiApp.inf {
    <LibraryClasses>
      NULL|MdeModulePkg/Library/DeviceManagerUiLib/DeviceManagerUiLib.inf
      NULL|MdeModulePkg/Library/BootManagerUiLib/BootManagerUiLib.inf
      NULL|MdeModulePkg/Library/BootMaintenanceManagerUiLib/BootMaintenanceManagerUiLib.inf
  }

  # Disk IO
  MdeModulePkg/Universal/Disk/DiskIoDxe/DiskIoDxe.inf
  MdeModulePkg/Universal/Disk/PartitionDxe/PartitionDxe.inf
  MdeModulePkg/Universal/Disk/UnicodeCollation/EnglishDxe/EnglishDxe.inf
  MdeModulePkg/Bus/Scsi/ScsiBusDxe/ScsiBusDxe.inf
  MdeModulePkg/Bus/Scsi/ScsiDiskDxe/ScsiDiskDxe.inf
  FatPkg/EnhancedFatDxe/Fat.inf

  # Shell
  ShellPkg/Application/Shell/Shell.inf {
    <LibraryClasses>
      ShellCommandLib|ShellPkg/Library/UefiShellCommandLib/UefiShellCommandLib.inf
      NULL|ShellPkg/Library/UefiShellLevel2CommandsLib/UefiShellLevel2CommandsLib.inf
      NULL|ShellPkg/Library/UefiShellLevel1CommandsLib/UefiShellLevel1CommandsLib.inf
      NULL|ShellPkg/Library/UefiShellLevel3CommandsLib/UefiShellLevel3CommandsLib.inf
      NULL|ShellPkg/Library/UefiShellDriver1CommandsLib/UefiShellDriver1CommandsLib.inf
      NULL|ShellPkg/Library/UefiShellDebug1CommandsLib/UefiShellDebug1CommandsLib.inf
      NULL|ShellPkg/Library/UefiShellInstall1CommandsLib/UefiShellInstall1CommandsLib.inf
      NULL|ShellPkg/Library/UefiShellNetwork1CommandsLib/UefiShellNetwork1CommandsLib.inf
      NULL|ShellPkg/Library/UefiShellAcpiViewCommandLib/UefiShellAcpiViewCommandLib.inf
      HandleParsingLib|ShellPkg/Library/UefiHandleParsingLib/UefiHandleParsingLib.inf
      PrintLib|MdePkg/Library/BasePrintLib/BasePrintLib.inf
      BcfgCommandLib|ShellPkg/Library/UefiShellBcfgCommandLib/UefiShellBcfgCommandLib.inf

    <PcdsFixedAtBuild>
      gEfiMdePkgTokenSpaceGuid.PcdDebugPropertyMask|0xFF
      gEfiShellPkgTokenSpaceGuid.PcdShellLibAutoInitialize|FALSE
      gEfiMdePkgTokenSpaceGuid.PcdUefiLibMaxPrintBufferSize|8000
  }
