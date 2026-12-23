/* SPDX-License-Identifier: GPL-2.0-only
 * One battery-class/charging implementation for all Switch boards. The Icosa
 * INF selects PdBoard=0, then the driver verifies T210 + the actual ODM board.
 * GPIO-backed B01 USB source ownership remains in its own compiled provider.
 */
#include "../../../../../t214/Hoag/drivers/SwitchBattery/src/switchbattery.c"
