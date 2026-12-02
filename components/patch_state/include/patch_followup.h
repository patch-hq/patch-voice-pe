// The follow-up wait: when a session goes quiet, how long the device keeps it
// open for the user to carry on before it ends the session.
//
// Patch says what the session is doing (audio.state). The wait runs only while
// Patch's latest state is `listening` and nothing is left to play; it starts a
// short settle after the last of the reply has played, and the session ends
// once it has run `followup_ms`. Any other state (the user has started
// speaking, Patch is thinking or speaking) or more audio stops it, and the next
// `listening` starts it afresh. The device does not judge for itself whether
// the user is talking.
//
// Pure C, host-testable.

#ifndef PATCH_FOLLOWUP_H
#define PATCH_FOLLOWUP_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// How long playback must have been finished before the wait starts, so the
// tail of a reply and the gap between its sentences never count as quiet.
#define PFU_SETTLE_MS 600

typedef enum {
    PFU_NONE = 0,
    PFU_WAIT_STARTED,    // show the follow-up countdown
    PFU_WAIT_STOPPED,    // Patch or the speaker is busy again: stop showing it
    PFU_END_SESSION,     // nobody carried on: end the session
} pfu_action_t;

typedef struct {
    int followup_ms;
    uint32_t epoch;      // the state epoch last seen
    int64_t quiet_since; // -1 while busy
    int64_t wait_at;     // when the wait started; -1 when not waiting
    bool ended;
} pfu_t;

void pfu_init(pfu_t *f, int followup_ms);

// Called every few tens of milliseconds for the life of a session.
// `listening`: Patch's latest state is `listening`. `state_epoch`: bumped on
// every state Patch reports, so a fresh `listening` restarts the wait.
// `playing`: reply audio is still arriving or queued on the speaker.
pfu_action_t pfu_tick(pfu_t *f, int64_t now_ms, bool listening, uint32_t state_epoch, bool playing);

#ifdef __cplusplus
}
#endif

#endif
