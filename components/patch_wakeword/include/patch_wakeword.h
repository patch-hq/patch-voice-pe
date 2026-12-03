// On-device wake-word using esp-sr's WakeNet (the same model HA Assist uses
// when `use_wake_word: true` is set on the HA Voice PE; "Hey Patch" / "Hi
// ESP" / "Alexa" depending on the model selected via menuconfig).
//
// Runs continuously on a dedicated task. When a wake fires, the registered
// callback runs in that task context. Caller must keep the callback short
// (e.g. just dispatch onto a queue or call patch_control_send_wake_detected
// + open the audio session).
//
// While the device is muted, this task is paused — no compute, no detection.

#ifndef PATCH_WAKEWORD_H
#define PATCH_WAKEWORD_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*patch_wakeword_handler_t)(void *user);

void patch_wakeword_init(patch_wakeword_handler_t handler, void *user);
void patch_wakeword_pause(void);    // call on mute / session-active
void patch_wakeword_resume(void);

// Diagnostics (spec/16 § Diagnostics). The cutoff is the per-window probability
// (0..255) the sliding window must average above to fire; 230 (0.90) ships.
void patch_wakeword_set_cutoff(uint8_t q8);
uint8_t patch_wakeword_get_cutoff(void);
// Detections and peak window probability since the last reset.
void patch_wakeword_stats(uint32_t *detections, uint8_t *peak, bool reset);

#ifdef __cplusplus
}
#endif

#endif
