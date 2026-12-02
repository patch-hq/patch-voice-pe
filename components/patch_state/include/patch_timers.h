// Timers and alarms as the device shows them (spec/16 § Timers and alarms).
//
// Patch keeps the state; each `timers` frame replaces the whole list. The device
// converts the server's end times to its own clock once, when the frame
// arrives, and then only reads the clock. It never decides a timer has rung:
// a timer that runs out locally just shows an empty ring until Patch says
// `ringing`.
//
// Pure C, host-testable. Not thread-safe: the caller serialises access.

#ifndef PATCH_TIMERS_H
#define PATCH_TIMERS_H

#include <stdbool.h>
#include <stdint.h>
#include "patch_control_frames.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char id[PCF_TIMER_ID_MAX];
    bool ringing;
    bool own;
    bool silenced;       // the user stopped it here; stays quiet until Patch drops it
    int64_t end_ms;      // device clock
    int64_t total_ms;
} ptm_entry_t;

typedef struct {
    ptm_entry_t e[PCF_TIMERS_MAX];
    int count;
} ptm_t;

typedef enum {
    PTM_NONE = 0,       // nothing to show
    PTM_COUNTDOWN,      // a timer this device set is running: draw `fraction`
    PTM_ALARM,          // something is ringing here and has not been stopped
} ptm_mode_t;

typedef struct {
    ptm_mode_t mode;
    float fraction;     // PTM_COUNTDOWN: time left over the whole (0..1)
} ptm_view_t;

void ptm_init(ptm_t *t);

// Replace the list from a `timers` frame received at device time `now_ms`.
// A timer that was silenced and is still ringing stays silenced.
void ptm_apply(ptm_t *t, const pcf_inbound_t *frame, int64_t now_ms);

ptm_view_t ptm_view(const ptm_t *t, int64_t now_ms);

// Silence every ringing timer here. Writes their ids to `ids` (up to `max`,
// each PCF_TIMER_ID_MAX bytes) so the caller can tell Patch; returns how many
// were silenced (0 when nothing was ringing).
int ptm_stop_ringing(ptm_t *t, char ids[][PCF_TIMER_ID_MAX], int max);

#ifdef __cplusplus
}
#endif

#endif
