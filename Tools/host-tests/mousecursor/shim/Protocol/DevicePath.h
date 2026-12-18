#ifndef Gshim_Protocol_DevicePath_h_
#define Gshim_Protocol_DevicePath_h_
typedef struct { UINT8 Type, SubType; UINT8 Length[2]; } EFI_DEVICE_PATH_PROTOCOL;
typedef EFI_DEVICE_PATH_PROTOCOL EFI_DEVICE_PATH;
typedef struct { EFI_DEVICE_PATH_PROTOCOL Header; EFI_GUID Guid; } VENDOR_DEVICE_PATH;
#define HARDWARE_DEVICE_PATH 1
#define HW_VENDOR_DP 4
#define END_DEVICE_PATH_TYPE 0x7f
#define END_ENTIRE_DEVICE_PATH_SUBTYPE 0xff
extern EFI_GUID gEfiDevicePathProtocolGuid;
#endif
