#include "patch_followup.h"

#include <stddef.h>

void pfu_init(pfu_t *f, int followup_ms) {
    if (!f) return;
    f->followup_ms = followup_ms;
    f->epoch = 0;
    f->quiet_since = -1;
    f->wait_at = -1;
    f->ended = false;
}

pfu_action_t pfu_tick(pfu_t *f, int64_t now_ms, bool listening, uint32_t state_epoch, bool playing) {
    if (!f || f->ended) return PFU_NONE;
    bool was_waiting = f->wait_at >= 0;
    if (state_epoch != f->epoch) {
        // Patch reported something new: whatever was being waited on is over.
        f->epoch = state_epoch;
        f->quiet_since = -1;
        f->wait_at = -1;
    }
    if (!listening || playing) {
        f->quiet_since = -1;
        f->wait_at = -1;
        return was_waiting ? PFU_WAIT_STOPPED : PFU_NONE;
    }
    if (f->quiet_since < 0) f->quiet_since = now_ms;
    if (f->wait_at < 0) {
        if (now_ms - f->quiet_since < PFU_SETTLE_MS) return was_waiting ? PFU_WAIT_STOPPED : PFU_NONE;
        f->wait_at = now_ms;
        return PFU_WAIT_STARTED;
    }
    if (now_ms - f->wait_at >= f->followup_ms) {
        f->ended = true;
        return PFU_END_SESSION;
    }
    return PFU_NONE;
}
