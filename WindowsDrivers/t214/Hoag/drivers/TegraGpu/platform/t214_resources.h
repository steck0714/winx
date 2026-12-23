/* SPDX-License-Identifier: MIT */
/* Shared by the HDH-001 ACPI table and the Windows render backend. */
#ifndef TEGRA_GPU_T214_RESOURCES_H
#define TEGRA_GPU_T214_RESOURCES_H

#define T214_GPU_ACPI_ID          "SWOA0F01"
#define T214_GPU_REG_BASE         0x57000000
#define T214_GPU_REG_SIZE         0x01000000
#define T214_GPU_BAR1_BASE        0x58000000
#define T214_GPU_BAR1_SIZE        0x01000000
#define T214_GPU_AUX_BASE         0x538F0000
#define T214_GPU_AUX_SIZE         0x00001000
/* Tegra GIC SPI 157/158, plus the 32 private interrupts for ACPI GSIs. */
#define T214_GPU_STALL_GSI        189
#define T214_GPU_NONSTALL_GSI     190
/* Optional CPU-side LIC forwarding for SPI 158. Only GPU bit 30 is owned.
 * FIR, FIR_SET/CLR, IER, IER_SET/CLR and IRQ/FIQ class, in LIC bank 4.
 */
#define T214_GPU_LIC_BASE         0x60004414
#define T214_GPU_LIC_SIZE         0x0000001C
#define T214_GPU_LIC_NONSTALL     0x40000000u

/* Narrow GPU power/clock registers, excluding the fan owner's CPU CAR
 * block. PLLP is read through that owner; PMIC access uses its SPB target.
 */
#define T214_GPU_POWER_RESOURCES(X) \
    X(0x60006280, 0x18) \
    X(0x6000667C, 0x04) \
    X(0x7000E6D4, 0x04) \
    X(0x70019970, 0x08) \
    X(0x70019AA8, 0x08)
#define T214_GPU_ID_RESOURCES(X) \
    X(0x70000804, 0x04) \
    X(0x7000F930, 0x04) \
    X(0x7000FB04, 0x04)
#define T214_GPU_EXTRA_RESOURCES(X) T214_GPU_POWER_RESOURCES(X) T214_GPU_ID_RESOURCES(X)
#define T214_GPU_RESOURCE_COUNT 11

/* Optional cold external-display bundle, Icosa/Iowa/Aula only. DCB/SOR1/
 * DPAUX1 from the fixed Switchroot SoC DTS. Narrow CAR/PMC/MC slices cover
 * the source-proven display lease; the CPU owner's first CAR page is read
 * through SwitchFan. The last three slices also occur in the NVDEC bundle
 * and are described/mapped only once when both capabilities are present. */
#define T210_DOCK_RESOURCES(X) \
    X(Dc,          0x54240000, 0x00040000, 1) \
    X(Sor,         0x54580000, 0x00040000, 1) \
    X(Aux,         0x54040000, 0x00040000, 1) \
    X(ResetL,      0x60006300, 0x00000008, 1) \
    X(GateL,       0x60006320, 0x00000008, 1) \
    X(GateU,       0x60006330, 0x00000008, 1) \
    X(DcSource,    0x6000613C, 0x00000004, 1) \
    X(Sclk,        0x60006400, 0x00000004, 0) \
    X(SorSource,   0x60006410, 0x00000004, 1) \
    X(PllD2,       0x600064B8, 0x00000008, 1) \
    X(ClkM,        0x6000655C, 0x00000004, 0) \
    X(PllD2Misc,   0x60006570, 0x0000000C, 1) \
    X(PllDp,       0x60006590, 0x00000014, 1) \
    X(PllVreg,     0x6000676C, 0x00000008, 1) \
    X(PmcSample,   0x7000E420, 0x00000004, 1) \
    X(PmcDpd,      0x7000E5B8, 0x00000014, 1) \
    X(McFlush,     0x70019200, 0x00000008, 1) \
    X(McDcbAsid,   0x70019244, 0x00000004, 0) \
    X(CarY,        0x60006298, 0x00000018, 1) \
    X(Pmc,         0x7000E42C, 0x00000010, 1) \
    X(Smmu,        0x70019010, 0x00000004, 0)
#define T210_DOCK_RESOURCE_COUNT 21
#define T210_DOCK_DC_GSI 106

#endif
