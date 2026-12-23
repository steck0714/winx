// Common B01 GPU apertures from the Windows GPU resource contract.
                Memory32Fixed (ReadWrite, T214_GPU_REG_BASE, T214_GPU_REG_SIZE)
                Memory32Fixed (ReadWrite, T214_GPU_BAR1_BASE, T214_GPU_BAR1_SIZE)
                Memory32Fixed (ReadWrite, T214_GPU_AUX_BASE, T214_GPU_AUX_SIZE)
#define GPU_POWER_ASL(Base, Size) Memory32Fixed (ReadWrite, Base, Size)
                T214_GPU_POWER_RESOURCES(GPU_POWER_ASL)
#undef GPU_POWER_ASL
#define GPU_ID_ASL(Base, Size) Memory32Fixed (ReadOnly, Base, Size)
                T214_GPU_ID_RESOURCES(GPU_ID_ASL)
#undef GPU_ID_ASL
