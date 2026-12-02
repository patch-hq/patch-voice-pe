// The host's audio events as the device reads them. The one that matters for
// interrupting a reply is audio.barge_in: it must be told apart from the
// tts_end that follows it, since only barge_in stops the speaker at once.

#include "patch_audio_events.h"
#include "test_helpers.h"

static void test_barge_in_is_its_own_event(void) {
    ASSERT_EQ_INT(pae_classify("{\"type\":\"audio.barge_in\",\"sessionId\":\"s\",\"at\":1700}"), PAE_BARGE_IN);
    ASSERT_EQ_INT(pae_classify("{\"type\":\"audio.tts_end\",\"sessionId\":\"s\",\"bargedIn\":true}"), PAE_TTS_END);
}

static void test_other_events(void) {
    ASSERT_EQ_INT(pae_classify("{\"type\":\"audio.tts_chunk\",\"sessionId\":\"s\"}"), PAE_TTS_CHUNK);
    ASSERT_EQ_INT(pae_classify("{\"type\":\"audio.state\",\"state\":\"listening\"}"), PAE_STATE);
    ASSERT_EQ_INT(pae_classify("{\"type\":\"audio.transcript_final\",\"text\":\"hi\"}"), PAE_TRANSCRIPT);
    ASSERT_EQ_INT(pae_classify("{\"type\":\"audio.error\",\"code\":\"x\"}"), PAE_ERROR);
    ASSERT_EQ_INT(pae_classify("{\"type\":\"audio.error\",\"code\":\"client_too_old\",\"message\":\"client too old, update (sent x)\"}"), PAE_CLIENT_TOO_OLD);
    ASSERT_EQ_INT(pae_classify("{\"type\":\"audio.heartbeat\"}"), PAE_UNKNOWN);
    ASSERT_EQ_INT(pae_classify(NULL), PAE_UNKNOWN);
}

// spec/03 audio.error: a notice is shown and the call carries on; only the
// other codes end it. A failed tool must not hang the device up mid-answer.
static void test_notices_carry_on(void) {
    ASSERT_EQ_INT(pae_classify("{\"type\":\"audio.error\",\"code\":\"voice_tool_failed\",\"message\":\"home-assistant failed: No entities matched\",\"sessionId\":\"s\"}"), PAE_NOTICE);
    ASSERT_EQ_INT(pae_classify("{\"type\":\"audio.error\",\"code\":\"voice_mcp_unavailable\",\"message\":\"m\"}"), PAE_NOTICE);
    ASSERT_EQ_INT(pae_classify("{\"type\":\"audio.error\",\"code\":\"mic_silent\",\"message\":\"m\"}"), PAE_NOTICE);
    ASSERT_EQ_INT(pae_classify("{\"type\":\"audio.error\",\"code\":\"video_unsupported\",\"message\":\"m\"}"), PAE_NOTICE);
    // A notice code named only in the message does not soften a fatal error.
    ASSERT_EQ_INT(pae_classify("{\"type\":\"audio.error\",\"code\":\"voice_session_limit\",\"message\":\"after \\\"voice_tool_failed\\\"\"}"), PAE_ERROR);
    ASSERT_EQ_INT(pae_classify("{\"type\":\"audio.error\",\"code\":\"local_unavailable\",\"message\":\"m\"}"), PAE_ERROR);
    ASSERT_EQ_INT(pae_classify("{\"type\":\"audio.error\",\"message\":\"no code\"}"), PAE_ERROR);
}

static void test_state_name(void) {
    char n[16];
    ASSERT_TRUE(pae_state_name("{\"type\":\"audio.state\",\"sessionId\":\"s\",\"state\":\"listening\"}", n, sizeof n));
    ASSERT_EQ_INT(strcmp(n, "listening"), 0);
    ASSERT_TRUE(pae_state_name("{\"state\":\"thinking\"}", n, sizeof n));
    ASSERT_EQ_INT(strcmp(n, "thinking"), 0);
    ASSERT_TRUE(!pae_state_name("{\"type\":\"audio.state\"}", n, sizeof n));
    ASSERT_TRUE(!pae_state_name("{\"state\":\"a-state-name-too-long\"}", n, sizeof n));
    ASSERT_TRUE(!pae_state_name(NULL, n, sizeof n));
}

int main(void) {
    fprintf(stderr, "test_audio_events:\n");
    TEST_RUN(test_barge_in_is_its_own_event);
    TEST_RUN(test_other_events);
    TEST_RUN(test_notices_carry_on);
    TEST_RUN(test_state_name);
    fprintf(stderr, "all passed\n");
    return 0;
}
