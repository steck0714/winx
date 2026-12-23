// Same narrow resource contract as canonical tegra-x1-wddm. Low CAR words
// remain with the existing CPU owner and are accessed through SwitchFan.
#define DOCK_ACCESS_0 ReadOnly
#define DOCK_ACCESS_1 ReadWrite
#define DOCK_ASL(name, base, size, writable) Memory32Fixed (DOCK_ACCESS_##writable, base, size)
                T210_DOCK_RESOURCES(DOCK_ASL)
#undef DOCK_ASL
#undef DOCK_ACCESS_0
#undef DOCK_ACCESS_1
