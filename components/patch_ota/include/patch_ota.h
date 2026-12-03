// Firmware updates, independent of Patch:
//  - the device checks a release manifest (default: this repo's latest GitHub
//    release) every few hours and installs a newer version, and
//  - anything on the local network can push a firmware file to
//    http://<device>/update with the device's token as a bearer.
#ifndef PATCH_OTA_H
#define PATCH_OTA_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// `update_url` may be empty to turn release checks off. `token` guards the
// push endpoint and must stay valid for the life of the program.
void patch_ota_start(const char *running_version, const char *update_url, const char *token,
                     const char *hostname);

// A newer release is only installed while `idle` returns true (no conversation
// open); otherwise it is retried every minute. Set before patch_ota_start.
void patch_ota_set_idle_check(bool (*idle)(void));

// True while a release is downloading: the device must not open a conversation,
// since the install ends in a restart.
bool patch_ota_installing(void);

// Check the release manifest now (also runs on a timer).
void patch_ota_check_now(void);

#ifdef __cplusplus
}
#endif

#endif
