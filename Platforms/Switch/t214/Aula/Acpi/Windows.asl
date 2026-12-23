// Aula GPU0 resources are from the board contributor's b518089 DSDT.
// The POST and Display A ranges belong to this firmware handoff.
        Device (GPU0)
        {
            Name (_HID, T214_GPU_ACPI_ID)
            Name (_UID, Zero)
            Name (_DEP, Package () { \_SB.FAN0 })
            Name (_CLS, Package () { 0x03, 0x02, Zero })
            Name (_CRS, ResourceTemplate ()
            {
#include "../../GpuWindowsResources.asl"
                Memory32Fixed (ReadWrite, T214_GPU_LIC_BASE, T214_GPU_LIC_SIZE)
                Memory32Fixed (ReadWrite, 0xF5A00000, 0x00384000)
                Memory32Fixed (ReadWrite, 0x54200000, 0x00004000)
                // DCS brightness belongs to the display KMD. DSIA span is
                // from Tegra210's SoC DTS; ODM4 verifies actual Aula at start.
                Memory32Fixed (ReadWrite, 0x54300000, 0x00040000)
                Memory32Fixed (ReadOnly, 0x7000F9D8, 4)
#ifdef SWITCH_DOCK_DISPLAY
#include "../../GpuDockWindowsResources.asl"
#endif
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { T214_GPU_STALL_GSI }
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { T214_GPU_NONSTALL_GSI }
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 105 }
#ifdef SWITCH_DOCK_DISPLAY
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { T210_DOCK_DC_GSI }
#endif
            })

            OperationRegion (HREG, SystemMemory, WINX_APB_MISC_GP_HIDREV, 4)
            Field (HREG, DWordAcc, NoLock, Preserve) { HREV, 32 }
            OperationRegion (OREG, SystemMemory, WINX_FUSE_ODM4_ADDRESS, 4)
            Field (OREG, DWordAcc, NoLock, Preserve) { ODM4, 32 }
            Method (_STA, 0, NotSerialized)
            {
                If (LNotEqual (And (HREV, WINX_HIDREV_CHIP_MAJOR), WINX_HIDREV_T210B01)) {
                    Return (Zero)
                }
                If (LEqual (And (ODM4, WINX_ODM4_TYPE_MASK), WINX_ODM4_AULA)) {
                    Return (0x0F)
                }
                Return (Zero)
            }
        }
