// Icosa uses the shared GM20B apertures plus the T210 speedo revision bits.
// Windows obtains the GPU rail through the installed board provider.
        Device (GPU0)
        {
            Name (_HID, T214_GPU_ACPI_ID)
            Name (_UID, Zero)
            Name (_DEP, Package () { \_SB.FAN0 })
            Name (_CLS, Package () { 0x03, 0x02, Zero })
            Name (_CRS, ResourceTemplate ()
            {
#include "../../../t214/GpuWindowsResources.asl"
                Memory32Fixed (ReadWrite, T214_GPU_LIC_BASE, T214_GPU_LIC_SIZE)
                Memory32Fixed (ReadOnly, WINX_T210_GPU_SPEEDO_REV_BASE, 12)
#ifdef SWITCH_ERISTA_DISPLAY
#include "../../../t214/GpuDisplayWindowsResources.asl"
#endif
#ifdef SWITCH_DOCK_DISPLAY
#include "../../../t214/GpuDockWindowsResources.asl"
                Memory32Fixed (ReadOnly, WINX_FUSE_ODM4_ADDRESS, 4)
#endif
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { T214_GPU_STALL_GSI }
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { T214_GPU_NONSTALL_GSI }
#ifdef SWITCH_ERISTA_DISPLAY
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 105 }
#endif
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
                If (LNotEqual (And (HREV, WINX_HIDREV_CHIP_MAJOR), WINX_HIDREV_T210)) {
                    Return (Zero)
                }
                If (LEqual (And (ODM4, WINX_ODM4_TYPE_MASK), WINX_ODM4_ICOSA)) {
                    Return (0x0F)
                }
                Return (Zero)
            }
        }
