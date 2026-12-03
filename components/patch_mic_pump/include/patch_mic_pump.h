// Single-producer mic pump.
//
// Owns the I2S RX channel handle (set externally via patch_mic_pump_attach).
// Spawns ONE task pinned to core 0 that reads 20 ms PCM frames from the
// channel and fans out to subscribed consumers via per-consumer queues.
//
// Consumers (wakeword, audio) MUST NOT call i2s_channel_read themselves.
// They subscribe and dequeue frames from their own queue. The producer
// never blocks on a full consumer queue — it drops the frame and rate-
// limits a warning log.
//
// Frame format: int16 PCM, mono, 16 kHz, 320 samples per frame (20 ms).
// Buffers are owned by a small free-list inside the producer; consumers get
// const pointers and call patch_mic_pump_release(buf) when done. This keeps
// the queue O(1) without a per-frame malloc.

#ifndef PATCH_MIC_PUMP_H
#define PATCH_MIC_PUMP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "patch_mic_pump_state.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PATCH_MIC_PUMP_FRAME_SAMPLES   320       // 20 ms @ 16 kHz mono
#define PATCH_MIC_PUMP_FRAME_BYTES     (PATCH_MIC_PUMP_FRAME_SAMPLES * sizeof(int16_t))

// Opaque borrowed frame. Consumer holds it for the duration of its work,
// then must call patch_mic_pump_release.
typedef struct patch_mic_frame_s patch_mic_frame_t;

// Returns the int16 PCM pointer + sample count for a borrowed frame.
const int16_t *patch_mic_frame_data(const patch_mic_frame_t *f);
size_t patch_mic_frame_samples(const patch_mic_frame_t *f);

// Initialise the pump. Pass the I2S RX channel handle (cast from
// i2s_chan_handle_t). Must be called once after patch_audio_init.
void patch_mic_pump_init(void *rx_chan);

// Subscribe / unsubscribe a consumer. Returns the consumer's queue handle
// (cast from QueueHandle_t). Items posted are `patch_mic_frame_t *`.
void *patch_mic_pump_subscribe(pmps_consumer_t c);
void  patch_mic_pump_unsubscribe(pmps_consumer_t c);

// Hardware-mute hint — while muted, the producer drains I2S but doesn't
// publish to any consumer.
void patch_mic_pump_set_muted(bool muted);

// Release a borrowed frame back to the free list.
void patch_mic_pump_release(const patch_mic_frame_t *f);

// The mic as it ships, per consumer: the XMOS channel kept (0 = full pipeline
// to AGC, 1 = up to noise suppression) and the shift from the 24-bit word in
// its 32-bit slot down to int16 (16 = unity; each step less is +6 dB).
// The wake word takes channel 1 at +12 dB: in the mic study (spec/16 §
// Diagnostics, 3 Dec 2026) it woke on 77% of trials across 0.5-5 m and TV,
// music and hoover noise against 64% for channel 0 at unity, with no false
// wakes in 20 min of the room and 3 min of loud noise. The uplink stays on
// channel 0 at unity: no setting transcribed better.
#define PATCH_MIC_WAKE_CHANNEL   1
#define PATCH_MIC_WAKE_SHIFT     14
#define PATCH_MIC_UPLINK_CHANNEL 0
#define PATCH_MIC_UPLINK_SHIFT   16

// Diagnostics (spec/16 § Diagnostics) change these per consumer, not persisted.
// Setters return false for an out-of-range value (channel 0/1, shift 12..20).
bool patch_mic_pump_set_channel(pmps_consumer_t c, int ch);
int  patch_mic_pump_get_channel(pmps_consumer_t c);
bool patch_mic_pump_set_shift(pmps_consumer_t c, int shift);
int  patch_mic_pump_get_shift(pmps_consumer_t c);

// Level tap: from begin to end, every frame packed the way `consumer` takes it
// is measured (and copied into `cap`, up to cap_max samples, when cap is not
// NULL), whether or not that consumer is listening.
typedef struct {
    uint32_t samples;
    int32_t peak;
    uint32_t clipped;
    int64_t sumsq;
    size_t cap_len;
} patch_mic_tap_t;
void patch_mic_pump_tap_begin(pmps_consumer_t consumer, int16_t *cap, size_t cap_max);
void patch_mic_pump_tap_end(patch_mic_tap_t *out);

// Injection (spec/16 § Diagnostics): mix `pcm` (n samples, PCM16 16 kHz) into
// the audio of the consumers in `consumer_mask` (bit per pmps_consumer_t),
// scaled by `gain`, on top of the microphone, from the next frame on. The
// buffer must stay valid until the clip is done or patch_mic_pump_inject_stop.
void patch_mic_pump_inject_start(const int16_t *pcm, size_t n, float gain, uint32_t consumer_mask);
bool patch_mic_pump_inject_active(void);
void patch_mic_pump_inject_stop(void);

// Diagnostic counters (snapshot).
void patch_mic_pump_get_stats(pmps_t *out);

#ifdef __cplusplus
}
#endif

#endif
