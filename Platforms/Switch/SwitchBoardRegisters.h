// SPDX-License-Identifier: BSD-2-Clause-Patent
// Constants shared by EDK II and the board-specific ACPI presence check.
#ifndef WINX_SWITCH_BOARD_REGISTERS_H
#define WINX_SWITCH_BOARD_REGISTERS_H

#define WINX_APB_MISC_GP_HIDREV    0x70000804
#define WINX_FUSE_ODM28_ADDRESS    0x7000FA40
#define WINX_I2C5_CLOCK_ENABLE     0x60006014
#define WINX_I2C5_RESET            0x60006008
#define WINX_I2C5_GATE             0x00008000
#define WINX_FUSE_ODM4_ADDRESS     0x7000F9D8
#define WINX_HIDREV_CHIP_MAJOR     0x0000FFF0
#define WINX_HIDREV_T210           0x00002110
#define WINX_HIDREV_T210B01        0x00002120

// ODM4 hardware-type fields occupy bits 2, 8 and 19:16. Compare in place.
#define WINX_ODM4_TYPE_MASK        0x000F0104
#define WINX_ODM4_ICOSA            0x00000004
#define WINX_ODM4_IOWA             0x00010000
#define WINX_ODM4_HOAG             0x00020000
#define WINX_ODM4_AULA             0x00040000

#define WINX_T210_GPU_SPEEDO_REV_BASE 0x7000FB88

#endif
