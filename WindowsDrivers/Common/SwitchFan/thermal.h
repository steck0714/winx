/* SPDX-License-Identifier: MIT */
#include "thermal-policy.h"
/* Same exported OS entry used by the retained SwBatt implementation.
 * Windows owns shutdown; never cut a PMIC rail or reset a running machine. */
NTSYSAPI NTSTATUS NTAPI ZwInitiatePowerAction(POWER_ACTION SystemAction,
    SYSTEM_POWER_STATE LightestSystemState, ULONG Flags, BOOLEAN Asynchronous);
#ifndef POWER_ACTION_OVERRIDE_APPS
#define POWER_ACTION_OVERRIDE_APPS 0x00000004
#endif
#ifndef POWER_ACTION_CRITICAL
#define POWER_ACTION_CRITICAL 0x80000000
#endif
static VOID SwThermalPoll(SW_THERMAL_POLICY *state, NTSTATUS status, ULONG temp)
{
    if (SwThermalSample(state, NT_SUCCESS(status), temp, KeQueryInterruptTime())) {
        NTSTATUS result = ZwInitiatePowerAction(PowerActionShutdownOff,
            PowerSystemShutdown, POWER_ACTION_CRITICAL | POWER_ACTION_OVERRIDE_APPS, TRUE);
        /* A failed OS request is retried at the next policy sample. */
        state->Requested = NT_SUCCESS(result);
    }
}
