// Timers as the device shows them: the ring counts down the timer this device
// set, an alarm shows only while something rings here, and Stop silences it
// until Patch drops the timer.

#include "patch_timers.h"
#include "test_helpers.h"

static void timer(pcf_inbound_t *f, const char *id, bool own, bool ringing,
                  int64_t ends_at, int64_t total) {
    pcf_timer_t *t = &f->timers[f->timer_count++];
    memset(t, 0, sizeof *t);
    snprintf(t->id, sizeof t->id, "%s", id);
    t->own = own; t->ringing = ringing; t->ends_at_ms = ends_at; t->total_ms = total;
}

static pcf_inbound_t frame(int64_t server_now) {
    pcf_inbound_t f;
    memset(&f, 0, sizeof f);
    f.kind = PCF_FRAME_TIMERS;
    f.server_now_ms = server_now;
    return f;
}

static void test_nothing_to_show(void) {
    ptm_t t; ptm_init(&t);
    ASSERT_EQ_INT(ptm_view(&t, 0).mode, PTM_NONE);
    pcf_inbound_t f = frame(1000);
    ptm_apply(&t, &f, 5);
    ASSERT_EQ_INT(ptm_view(&t, 5).mode, PTM_NONE);
}

static void test_countdown_drains_on_the_device_clock(void) {
    ptm_t t; ptm_init(&t);
    pcf_inbound_t f = frame(1000000);                 // server clock is far from ours
    timer(&f, "a", true, false, 1000000 + 60000, 60000);
    ptm_apply(&t, &f, 500);                           // device clock: 500 ms at receipt
    ptm_view_t v = ptm_view(&t, 500);
    ASSERT_EQ_INT(v.mode, PTM_COUNTDOWN);
    ASSERT_TRUE(v.fraction > 0.999f);
    v = ptm_view(&t, 500 + 30000);
    ASSERT_TRUE(v.fraction > 0.499f && v.fraction < 0.501f);
    v = ptm_view(&t, 500 + 70000);                    // ran out locally: empty, not ringing
    ASSERT_EQ_INT(v.mode, PTM_COUNTDOWN);
    ASSERT_TRUE(v.fraction == 0.0f);
}

static void test_countdown_follows_the_soonest_own_timer_only(void) {
    ptm_t t; ptm_init(&t);
    pcf_inbound_t f = frame(0);
    timer(&f, "other", false, false, 10000, 600000);  // set on another device: not drawn
    timer(&f, "late", true, false, 120000, 120000);
    timer(&f, "soon", true, false, 30000, 60000);
    ptm_apply(&t, &f, 0);
    ptm_view_t v = ptm_view(&t, 0);
    ASSERT_EQ_INT(v.mode, PTM_COUNTDOWN);
    ASSERT_TRUE(v.fraction > 0.499f && v.fraction < 0.501f);   // 30 s of "soon"'s 60 s
}

static void test_someone_elses_timer_is_not_a_countdown(void) {
    ptm_t t; ptm_init(&t);
    pcf_inbound_t f = frame(0);
    timer(&f, "other", false, false, 10000, 60000);
    ptm_apply(&t, &f, 0);
    ASSERT_EQ_INT(ptm_view(&t, 0).mode, PTM_NONE);
}

static void test_ringing_beats_countdown_whoever_set_it(void) {
    ptm_t t; ptm_init(&t);
    pcf_inbound_t f = frame(0);
    timer(&f, "run", true, false, 50000, 60000);
    timer(&f, "ring", false, true, 0, 60000);         // sounds here: the setter is offline
    ptm_apply(&t, &f, 0);
    ASSERT_EQ_INT(ptm_view(&t, 0).mode, PTM_ALARM);
}

static void test_stop_silences_and_reports_the_ids(void) {
    ptm_t t; ptm_init(&t);
    pcf_inbound_t f = frame(0);
    timer(&f, "r1", true, true, 0, 60000);
    timer(&f, "r2", true, true, 0, 60000);
    timer(&f, "run", true, false, 30000, 60000);
    ptm_apply(&t, &f, 0);
    char ids[PCF_TIMERS_MAX][PCF_TIMER_ID_MAX];
    ASSERT_EQ_INT(ptm_stop_ringing(&t, ids, PCF_TIMERS_MAX), 2);
    ASSERT_EQ_STR(ids[0], "r1");
    ASSERT_EQ_STR(ids[1], "r2");
    ASSERT_EQ_INT(ptm_view(&t, 0).mode, PTM_COUNTDOWN);       // quiet; the running one shows
    ASSERT_EQ_INT(ptm_stop_ringing(&t, ids, PCF_TIMERS_MAX), 0);
}

static void test_silenced_stays_silent_until_patch_drops_it(void) {
    ptm_t t; ptm_init(&t);
    pcf_inbound_t f = frame(0);
    timer(&f, "r1", true, true, 0, 60000);
    ptm_apply(&t, &f, 0);
    char ids[PCF_TIMERS_MAX][PCF_TIMER_ID_MAX];
    ptm_stop_ringing(&t, ids, PCF_TIMERS_MAX);
    ptm_apply(&t, &f, 100);                          // Patch resends it still ringing (link was down)
    ASSERT_EQ_INT(ptm_view(&t, 100).mode, PTM_NONE);
    pcf_inbound_t gone = frame(0);
    ptm_apply(&t, &gone, 200);                       // Patch dropped it
    ptm_apply(&t, &f, 300);                          // a new ring with the same id is a new ring
    ASSERT_EQ_INT(ptm_view(&t, 300).mode, PTM_ALARM);
}

static void test_a_new_ring_after_a_silenced_one_sounds(void) {
    ptm_t t; ptm_init(&t);
    pcf_inbound_t f = frame(0);
    timer(&f, "r1", true, true, 0, 60000);
    ptm_apply(&t, &f, 0);
    char ids[PCF_TIMERS_MAX][PCF_TIMER_ID_MAX];
    ptm_stop_ringing(&t, ids, PCF_TIMERS_MAX);
    timer(&f, "r2", true, true, 0, 60000);
    ptm_apply(&t, &f, 10);
    ASSERT_EQ_INT(ptm_view(&t, 10).mode, PTM_ALARM);
}

int main(void) {
    fprintf(stderr, "test_timers\n");
    TEST_RUN(test_nothing_to_show);
    TEST_RUN(test_countdown_drains_on_the_device_clock);
    TEST_RUN(test_countdown_follows_the_soonest_own_timer_only);
    TEST_RUN(test_someone_elses_timer_is_not_a_countdown);
    TEST_RUN(test_ringing_beats_countdown_whoever_set_it);
    TEST_RUN(test_stop_silences_and_reports_the_ids);
    TEST_RUN(test_silenced_stays_silent_until_patch_drops_it);
    TEST_RUN(test_a_new_ring_after_a_silenced_one_sounds);
    return 0;
}
