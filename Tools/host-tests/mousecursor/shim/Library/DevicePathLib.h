#ifndef Gshim_Library_DevicePathLib_h_
#define Gshim_Library_DevicePathLib_h_
#include "../Protocol/DevicePath.h"
static inline BOOLEAN IsDevicePathEnd (const void *N) { const EFI_DEVICE_PATH_PROTOCOL *P = N; return P->Type == END_DEVICE_PATH_TYPE && P->SubType == END_ENTIRE_DEVICE_PATH_SUBTYPE; }
static inline EFI_DEVICE_PATH_PROTOCOL *NextDevicePathNode (const void *N) { const EFI_DEVICE_PATH_PROTOCOL *P = N; return (EFI_DEVICE_PATH_PROTOCOL *)((const UINT8 *)P + (P->Length[0] | (P->Length[1] << 8))); }
static inline BOOLEAN CompareGuid (const EFI_GUID *A, const EFI_GUID *B) { return memcmp (A, B, sizeof (EFI_GUID)) == 0; }
#endif
