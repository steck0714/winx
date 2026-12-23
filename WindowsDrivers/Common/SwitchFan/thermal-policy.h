/* SPDX-License-Identifier: MIT
 * SwBatt 832d090: 85 C, three plausible readings spaced by its 5 s poll.
 * KeQueryInterruptTime uses 100 ns units. Sensor errors break the streak.
 */
#ifndef SWITCH_THERMAL_POLICY_H
#define SWITCH_THERMAL_POLICY_H
typedef struct {
    unsigned Samples, Requested;
    unsigned long long LastSample;
} SW_THERMAL_POLICY;

static inline int SwThermalSample(SW_THERMAL_POLICY *state, int valid,
                                  unsigned celsius, unsigned long long now)
{
    if (state->Requested) return 0;
    if (!valid || celsius < 85 || celsius >= 125) {
        state->Samples = 0;
        state->LastSample = 0;
        return 0;
    }
    if (state->Samples && now >= state->LastSample &&
        now - state->LastSample < 50000000ULL) return 0;
    state->LastSample = now;
    if (state->Samples < 3) ++state->Samples;
    return state->Samples == 3;
}
#endif
