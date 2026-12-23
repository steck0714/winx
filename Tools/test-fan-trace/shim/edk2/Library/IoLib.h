#pragma once
#include <Uefi.h>
#include "regmodel.hpp"
static inline UINT32 MmioRead32(UINTN address) { return reg_read(address); }
