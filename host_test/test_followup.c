// The follow-up wait follows Patch's state: it never runs while Patch is
// thinking, transcribing or speaking, so a slow answer is not taken for a quiet
// session, and the session ends only after followup_ms of Patch listening with
// nothing playing.

#include "patch_followup.h"
#include "test_helpers.h"

#define WAIT 5000

// Advance in 50 ms ticks; return the first action that is not PFU_NONE.
static pfu_action_t run(pfu_t *f, int64_t *now, int ms, bool listening, uint32_t epoch, bool playing) {
    for (int t = 0; t < ms; t += 50) {
        *now += 50;
        pfu_action_t a = pfu_tick(f, *now, listening, epoch, playing);
        if (a != PFU_NONE) return a;
    }
    return PFU_NONE;
}

static void test_quiet_session_ends_after_the_wait(void) {
    pfu_t f; pfu_init(&f, WAIT);
    int64_t now = 0;
    ASSERT_EQ_INT(run(&f, &now, 1000, true, 1, false), PFU_WAIT_STARTED);
    ASSERT_EQ_INT(run(&f, &now, WAIT - 100, true, 1, false), PFU_NONE);
    ASSERT_EQ_INT(run(&f, &now, 200, true, 1, false), PFU_END_SESSION);
    ASSERT_EQ_INT(run(&f, &now, 10000, true, 1, false), PFU_NONE);  // once
}

// 2 Dec: the user spoke again while Patch was thinking; the old firmware took
// that for a quiet session, showed the countdown, then took noise for speech
// and listened again. Thinking is not quiet.
static void test_thinking_never_counts_down(void) {
    pfu_t f; pfu_init(&f, WAIT);
    int64_t now = 0;
    ASSERT_EQ_INT(run(&f, &now, 1000, true, 1, false), PFU_WAIT_STARTED);   // session opened
    ASSERT_EQ_INT(run(&f, &now, 100, false, 2, false), PFU_WAIT_STOPPED);   // transcribing
    ASSERT_EQ_INT(run(&f, &now, 20000, false, 3, false), PFU_NONE);         // thinking, 20 s
    ASSERT_EQ_INT(run(&f, &now, 8000, false, 4, true), PFU_NONE);           // speaking
}

static void test_wait_starts_after_the_reply_has_played(void) {
    pfu_t f; pfu_init(&f, WAIT);
    int64_t now = 0;
    // Patch says listening while the paced reply is still playing out.
    ASSERT_EQ_INT(run(&f, &now, 1500, true, 5, true), PFU_NONE);
    int64_t played = now;
    ASSERT_EQ_INT(run(&f, &now, 2000, true, 5, false), PFU_WAIT_STARTED);
    ASSERT_TRUE(now - played >= PFU_SETTLE_MS);
    ASSERT_EQ_INT(run(&f, &now, WAIT + 100, true, 5, false), PFU_END_SESSION);
}

static void test_the_user_carrying_on_stops_the_wait_and_a_fresh_listening_restarts_it(void) {
    pfu_t f; pfu_init(&f, WAIT);
    int64_t now = 0;
    ASSERT_EQ_INT(run(&f, &now, 1000, true, 1, false), PFU_WAIT_STARTED);
    ASSERT_EQ_INT(run(&f, &now, 4000, true, 1, false), PFU_NONE);
    ASSERT_EQ_INT(run(&f, &now, 50, false, 2, false), PFU_WAIT_STOPPED);    // transcribing
    ASSERT_EQ_INT(run(&f, &now, 3000, false, 2, false), PFU_NONE);
    // Words not for Patch: listening again, and the full wait starts over.
    ASSERT_EQ_INT(run(&f, &now, 1000, true, 3, false), PFU_WAIT_STARTED);
    ASSERT_EQ_INT(run(&f, &now, WAIT - 100, true, 3, false), PFU_NONE);
    ASSERT_EQ_INT(run(&f, &now, 200, true, 3, false), PFU_END_SESSION);
}

static void test_a_new_listening_mid_wait_restarts_it(void) {
    pfu_t f; pfu_init(&f, WAIT);
    int64_t now = 0;
    ASSERT_EQ_INT(run(&f, &now, 1000, true, 1, false), PFU_WAIT_STARTED);
    ASSERT_EQ_INT(run(&f, &now, 4000, true, 1, false), PFU_NONE);
    // transcribing and back to listening between two ticks
    ASSERT_EQ_INT(run(&f, &now, 50, true, 3, false), PFU_WAIT_STOPPED);
    ASSERT_EQ_INT(run(&f, &now, 1000, true, 3, false), PFU_WAIT_STARTED);
    ASSERT_EQ_INT(run(&f, &now, WAIT - 100, true, 3, false), PFU_NONE);
}

int main(void) {
    fprintf(stderr, "test_followup:\n");
    TEST_RUN(test_quiet_session_ends_after_the_wait);
    TEST_RUN(test_thinking_never_counts_down);
    TEST_RUN(test_wait_starts_after_the_reply_has_played);
    TEST_RUN(test_the_user_carrying_on_stops_the_wait_and_a_fresh_listening_restarts_it);
    TEST_RUN(test_a_new_listening_mid_wait_restarts_it);
    fprintf(stderr, "all passed\n");
    return 0;
}
