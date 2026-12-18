/* host-test shim: MouseCursorDxe.c only needs the GUID of the touch panel's device path */
#ifndef Gshim_TouchPanel_h_
#define Gshim_TouchPanel_h_
#define PLAT_TOUCH_DEVICE_GUID \
    { 0x2abf720d, 0x6e2a, 0x4caa, { 0x80, 0x96, 0x31, 0x7e, 0xf8, 0x27, 0x5b, 0x70 } }
#endif
