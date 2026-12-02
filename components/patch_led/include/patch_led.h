// WS2812 LED ring driver for the HA Voice PE.
//
// 12 RGB LEDs on a single GPIO. Driven via the espressif/led_strip component
// using RMT. Renderer thread owns a periodic 60 Hz tick; pattern + colour
// come from patch_led_table given the current pds_state_t.

#ifndef PATCH_LED_H
#define PATCH_LED_H

#include "patch_device_state.h"

#ifdef __cplusplus
extern "C" {
#endif

// Initialise GPIO + RMT. Must be called before patch_led_set().
void patch_led_init(void);

// Set the LED ring to render the pattern for the given device state.
// Called from any task; cheap (just stores the state, the renderer task
// picks it up next tick).
void patch_led_set(pds_state_t state);

/** Show a volume level (0..max) on the ring for ~1.5 s, over the state pattern. */
void patch_led_show_level(int level, int max);

/** Conversation phase. While not NONE it decides the ring, over the device state. */
typedef enum {
    PLED_PHASE_NONE = 0,  // off / the device state's own pattern
    PLED_PHASE_LISTENING, // solid white: the user is talking
    PLED_PHASE_THINKING,  // white, spinning: waiting on the agent
    PLED_PHASE_SPEAKING,  // white glow that follows the reply's loudness
    PLED_PHASE_FOLLOWUP,  // dim white ring draining away over the follow-up window
} pled_phase_t;

void patch_led_set_phase(pled_phase_t phase);

/** Where the speaking glow reads the reply's loudness (0..1), and the follow-up window length. */
void patch_led_set_level_source(float (*level)(void));
void patch_led_set_followup_ms(int ms);

/**
 * Timers on the ring. The source is read every frame and says what to draw:
 * nothing, a countdown (`*fraction` of the ring still lit, draining), or an
 * alarm (the whole ring flashing). The countdown shows only while the device
 * is idle; the alarm shows over everything but setup.
 */
typedef enum { PLED_TIMER_NONE = 0, PLED_TIMER_COUNTDOWN, PLED_TIMER_ALARM } pled_timer_t;
void patch_led_set_timer_source(pled_timer_t (*source)(float *fraction));

#ifdef __cplusplus
}
#endif

#endif
