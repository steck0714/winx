/* SPDX-License-Identifier: GPL-2.0-only
 * Switchroot DTS cf785c4c176499b301170d79fe57b77f365b73cd:
 * tegra210-odin-pmic.dtsi, tegra210b01-nx-pmic.dtsi and Vali override.
 * Kernel 2d0059fd3167a8df756de2aa0489d4aa70a9fc15, bq2419x-charger.c:
 * thermal limits 0..50 C, temperature bands, 512+64*n mA / 3504+16*n mV.
 * TI SLUSBG7A REG02/04/05: JEITA_ISET is read, never assumed to be 50%.
 */
#ifndef SWITCH_BOARD_CHARGE_H
#define SWITCH_BOARD_CHARGE_H
#include <stdint.h>

typedef struct {
    uint8_t Current, Voltage; /* ICHG/VREG field codes, without unrelated bits */
    uint8_t Hold;
} SWBAT_BOARD_CHARGE_PLAN;

typedef struct {
    uint8_t Saved, Hold, MaxCurrent, MaxVoltage;
    uint8_t LastCurrent, LastVoltage, Written, PolicyDisabled, ChargerKnown;
    uint16_t GaugeStatus, Age, Cycles;
    int32_t LastStatus;
    uint64_t SampleTime;
} SWBAT_BOARD_CHARGE_STATE;

/* Runtime boot limits are ceilings, not proof of a battery model or age.
 * Preserve a bootloader's lower limit. Never infer battery version from SoC.
 * UnknownParameterX in the Atmosphere 3e89150 reference is not treated as a
 * decoded cycle counter. Gauge calibration/aging state is read-only here.
 */
static inline int SwBatBoardChargePlan(unsigned board, int temperature_q8,
    unsigned boot_current, unsigned boot_voltage, unsigned jeita_iset,
    SWBAT_BOARD_CHARGE_PLAN *out)
{
    static const int bands[2][4]={{3,16,50,59},{0,18,47,58}};
    static const unsigned current[2][4]={{512,768,2048,2048},{512,640,1664,1664}};
    static const unsigned voltage[2][4]={{4208,4208,4208,3952},{4320,4320,4320,4080}};
    if (!out || board>3 || boot_current>63 || boot_voltage>63 || jeita_iset>1) return 0;
    unsigned profile=board==1, index=0;
    while(index<3 && temperature_q8>bands[profile][index]*256) ++index;
    unsigned ma=current[profile][index], mv=voltage[profile][index];
    // Only compensate a cold JEITA band with the percentage actually read.
    if (temperature_q8>=0 && temperature_q8<=10*256) ma*=jeita_iset?5:2;
    unsigned ic=(ma-512)/64, vc=(mv-3504)/16;
    if(ic>boot_current)ic=boot_current;
    if(vc>boot_voltage)vc=boot_voltage;
    out->Current=(uint8_t)ic;out->Voltage=(uint8_t)vc;
    out->Hold=(uint8_t)(temperature_q8<0 || temperature_q8>50*256);
    return 1;
}
#endif
