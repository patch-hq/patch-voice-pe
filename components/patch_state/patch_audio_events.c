#include "patch_audio_events.h"

#include <stdio.h>
#include <string.h>

// Patch's AUDIO_NOTICE_CODES (packages/wire/src/audio.ts, spec/03 audio.error):
// shown, and the session carries on. Every other code ends the session.
static const char *const NOTICE_CODES[] = {
    "voice_tool_failed",
    "voice_mcp_unavailable",
    "mic_silent",
    "video_unsupported",
};

// The string value of `"key":"..."` in a flat JSON body, copied into `out`.
static bool json_string_field(const char *body, const char *key, char *out, size_t n) {
    char pat[40];
    int k = snprintf(pat, sizeof pat, "\"%s\":\"", key);
    if (k <= 0 || (size_t)k >= sizeof pat) return false;
    const char *v = strstr(body, pat);
    if (!v) return false;
    v += k;
    size_t len = strcspn(v, "\"");
    if (len == 0 || len >= n) return false;
    memcpy(out, v, len);
    out[len] = '\0';
    return true;
}

pae_kind_t pae_classify(const char *body) {
    if (!body) return PAE_UNKNOWN;
    if (strstr(body, "audio.barge_in")) return PAE_BARGE_IN;
    if (strstr(body, "audio.tts_chunk")) return PAE_TTS_CHUNK;
    if (strstr(body, "\"audio.state\"")) return PAE_STATE;
    if (strstr(body, "audio.transcript_final")) return PAE_TRANSCRIPT;
    if (strstr(body, "audio.tts_end")) return PAE_TTS_END;
    if (strstr(body, "audio.error")) {
        char code[32];
        if (!json_string_field(body, "code", code, sizeof code)) return PAE_ERROR;
        if (strcmp(code, "client_too_old") == 0) return PAE_CLIENT_TOO_OLD;
        for (size_t i = 0; i < sizeof NOTICE_CODES / sizeof NOTICE_CODES[0]; i++) {
            if (strcmp(code, NOTICE_CODES[i]) == 0) return PAE_NOTICE;
        }
        return PAE_ERROR;
    }
    return PAE_UNKNOWN;
}

bool pae_state_name(const char *body, char *out, size_t n) {
    if (!body || !out || n == 0) return false;
    const char *st = strstr(body, "\"state\":\"");
    if (!st) return false;
    st += 9;
    size_t len = strcspn(st, "\"");
    if (len == 0 || len >= n) return false;
    memcpy(out, st, len);
    out[len] = '\0';
    return true;
}
