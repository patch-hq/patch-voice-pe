#include "patch_audio_events.h"

#include <string.h>

pae_kind_t pae_classify(const char *body) {
    if (!body) return PAE_UNKNOWN;
    if (strstr(body, "audio.barge_in")) return PAE_BARGE_IN;
    if (strstr(body, "audio.tts_chunk")) return PAE_TTS_CHUNK;
    if (strstr(body, "\"audio.state\"")) return PAE_STATE;
    if (strstr(body, "audio.transcript_final")) return PAE_TRANSCRIPT;
    if (strstr(body, "audio.tts_end")) return PAE_TTS_END;
    if (strstr(body, "audio.error")) {
        return strstr(body, "\"client_too_old\"") ? PAE_CLIENT_TOO_OLD : PAE_ERROR;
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
