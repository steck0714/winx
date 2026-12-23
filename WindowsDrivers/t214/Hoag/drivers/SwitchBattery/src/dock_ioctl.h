/* SPDX-License-Identifier: MIT OR GPL-2.0-only */
#ifndef SWBAT_DOCK_IOCTL_H
#define SWBAT_DOCK_IOCTL_H
#define IOCTL_SWBAT_GET_DOCK_STATUS 0x00226064u
#define SWBAT_DOCK_VERSION 1u
#define SWBAT_DOCK_VALID 1u
#define SWBAT_DOCK_CONFIGURED 2u
#define SWBAT_DOCK_HUB_READY 4u
#define SWBAT_DOCK_NINTENDO 8u
#define SWBAT_DOCK_OWNER_RETAINED 16u
/* Cached protocol state only. Configured is NOT evidence of trained SOR,
 * monitor HPD, pixels, USB enumeration or physical acceptance. */
typedef struct {
    unsigned int Version, Flags, Board, Epoch, Phase, Lanes, CableSide;
    unsigned int DpStatus, SampleAgeMs, LastStatus, ProtocolError, Reserved;
} SWBAT_DOCK_STATUS;
#endif
