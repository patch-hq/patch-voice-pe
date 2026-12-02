#include "patch_timers.h"

#include <string.h>

void ptm_init(ptm_t *t) { memset(t, 0, sizeof *t); }

void ptm_apply(ptm_t *t, const pcf_inbound_t *f, int64_t now_ms) {
    ptm_t next;
    ptm_init(&next);
    for (int i = 0; i < f->timer_count && i < PCF_TIMERS_MAX; i++) {
        const pcf_timer_t *in = &f->timers[i];
        ptm_entry_t *o = &next.e[next.count++];
        memcpy(o->id, in->id, sizeof o->id);
        o->ringing = in->ringing;
        o->own = in->own;
        // Server clock to device clock, by how long is left.
        o->end_ms = now_ms + (in->ends_at_ms - f->server_now_ms);
        o->total_ms = in->total_ms;
        for (int j = 0; j < t->count; j++) {
            if (strcmp(t->e[j].id, o->id) == 0) {
                o->silenced = t->e[j].silenced && o->ringing;
                break;
            }
        }
    }
    *t = next;
}

ptm_view_t ptm_view(const ptm_t *t, int64_t now_ms) {
    ptm_view_t v = { PTM_NONE, 0.0f };
    const ptm_entry_t *soonest = NULL;
    for (int i = 0; i < t->count; i++) {
        const ptm_entry_t *e = &t->e[i];
        if (e->ringing) {
            if (!e->silenced) { v.mode = PTM_ALARM; return v; }
        } else if (e->own && (!soonest || e->end_ms < soonest->end_ms)) {
            soonest = e;
        }
    }
    if (soonest) {
        int64_t left = soonest->end_ms - now_ms;
        if (left < 0) left = 0;
        float f = (float)left / (float)soonest->total_ms;
        v.mode = PTM_COUNTDOWN;
        v.fraction = f > 1.0f ? 1.0f : f;
    }
    return v;
}

int ptm_stop_ringing(ptm_t *t, char ids[][PCF_TIMER_ID_MAX], int max) {
    int n = 0;
    for (int i = 0; i < t->count; i++) {
        ptm_entry_t *e = &t->e[i];
        if (!e->ringing || e->silenced) continue;
        e->silenced = true;
        if (n < max) memcpy(ids[n], e->id, PCF_TIMER_ID_MAX);
        n++;
    }
    return n < max ? n : max;
}
