// Which event the host sent on the audio WSS (the JSON text frames). Pure C so
// the host tests can pin what each one means.
#pragma once

typedef enum {
    PAE_UNKNOWN = 0,
    PAE_TTS_CHUNK,      // reply audio starts
    PAE_TTS_END,        // the reply is complete
    PAE_BARGE_IN,       // the user spoke over the reply: stop playing now
    PAE_STATE,          // audio.state
    PAE_TRANSCRIPT,     // audio.transcript_final
    PAE_ERROR,          // audio.error
    PAE_CLIENT_TOO_OLD, // audio.error code client_too_old: Patch refused this firmware
} pae_kind_t;

pae_kind_t pae_classify(const char *body);
