#include "patch_control.h"
#include "esp_heap_caps.h"

#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_websocket_client.h"
#include "patch_tls.h"

#define CONTROL_FRAME_MAX (64 * 1024)
static const char *TAG = "patch-control";

static patch_control_cfg_t s_cfg = {0};
static esp_websocket_client_handle_t s_ws = NULL;
static volatile bool s_linked = false;
static SemaphoreHandle_t s_lock = NULL;
static volatile bool s_closed = false;  // the client stopped itself after a clean close
static char *s_auth_header = NULL;  // heap-allocated "Authorization: Bearer <jwt>\r\n"; references s_cfg.bearer_jwt content once

static bool send_text_frame(const char *json, size_t len) {
    if (!s_ws || !esp_websocket_client_is_connected(s_ws)) return false;
    int sent = esp_websocket_client_send_text(s_ws, json, len, pdMS_TO_TICKS(200));
    return sent >= 0;
}

static void send_hello(void) {
    char buf[256];
    size_t n = 0;
    bool muted = s_cfg.get_muted ? s_cfg.get_muted(s_cfg.user) : false;
    pcf_status_t st = pcf_encode_hello(buf, sizeof buf, &n,
                                       s_cfg.device_id, s_cfg.fw_version, muted);
    if (st != PCF_OK) {
        ESP_LOGE(TAG, "encode hello failed: %d", (int)st);
        return;
    }
    if (!send_text_frame(buf, n)) ESP_LOGW(TAG, "hello send failed");
}

static void on_event(void *handler_args, esp_event_base_t base,
                     int32_t event_id, void *event_data) {
    (void)handler_args; (void)base;
    esp_websocket_event_data_t *d = (esp_websocket_event_data_t *)event_data;
    switch (event_id) {
        case WEBSOCKET_EVENT_CONNECTED:
            ESP_LOGI(TAG, "control ws connected");
            s_linked = true;
            send_hello();
            if (s_cfg.on_link_up) s_cfg.on_link_up(s_cfg.user);
            break;
        case WEBSOCKET_EVENT_DATA: {
            // A text frame can arrive in pieces (a read ends mid-frame when
            // frames come back to back): put it back together before decoding.
            static char *frame;
            static size_t frame_len;
            if (d->data_len <= 0) break;
            const char *body = (const char *)d->data_ptr;
            size_t body_len = (size_t)d->data_len;
            if (d->payload_len > d->data_len) {
                if (d->payload_offset == 0) {
                    if (d->op_code != 0x1 || d->payload_len > CONTROL_FRAME_MAX) {
                        ESP_LOGW(TAG, "dropping a %d-byte control frame", d->payload_len);
                        free(frame);
                        frame = NULL;
                        break;
                    }
                    free(frame);
                    frame = heap_caps_malloc((size_t)d->payload_len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                    frame_len = 0;
                }
                if (!frame || (size_t)d->payload_offset != frame_len ||
                    frame_len + (size_t)d->data_len > (size_t)d->payload_len) {
                    ESP_LOGW(TAG, "control frame pieces out of order; dropped");
                    free(frame);
                    frame = NULL;
                    break;
                }
                memcpy(frame + frame_len, d->data_ptr, (size_t)d->data_len);
                frame_len += (size_t)d->data_len;
                if (frame_len < (size_t)d->payload_len) break;  // more to come
                body = frame;
                body_len = frame_len;
            } else if (d->op_code != 0x1) {
                break;  // text only
            }
            pcf_inbound_t inb;
            pcf_status_t st = pcf_decode(body, body_len, &inb);
            if (st == PCF_ERR_UNKNOWN_FRAME) {
                ESP_LOGI(TAG, "ignoring unknown control frame");
            } else if (st != PCF_OK) {
                ESP_LOGW(TAG, "control decode err=%d body=%.*s", (int)st,
                         (int)(body_len > 160 ? 160 : body_len), body);
            } else if (s_cfg.on_inbound) {
                s_cfg.on_inbound(&inb, s_cfg.user);
            }
            if (body == frame) {
                free(frame);
                frame = NULL;
            }
            break;
        }
        case WEBSOCKET_EVENT_CLOSED:
            // A close the server started (a restart, a deploy) ends the
            // client's task for good: auto-reconnect only covers network
            // errors. The supervisor starts it again.
            s_closed = true;
            /* fall through */
        case WEBSOCKET_EVENT_DISCONNECTED:
        case WEBSOCKET_EVENT_ERROR:
            if (s_linked) {
                ESP_LOGW(TAG, "control ws lost (event=%d)", (int)event_id);
                s_linked = false;
                if (s_cfg.on_link_down) s_cfg.on_link_down(s_cfg.user);
            }
            break;
        default: break;
    }
}

static void supervisor_task(void *arg) {
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(500));
        if (!s_closed || !s_ws) continue;
        // Jittered so a fleet a restart closed together doesn't return together.
        vTaskDelay(pdMS_TO_TICKS(1000 + esp_random() % 2000));
        s_closed = false;
        esp_websocket_client_stop(s_ws);  // already stopped; clears its state
        esp_err_t err = esp_websocket_client_start(s_ws);
        ESP_LOGI(TAG, "control ws restarting after close: %s", esp_err_to_name(err));
        if (err != ESP_OK) s_closed = true;  // try again next round
    }
}

void patch_control_start(const patch_control_cfg_t *cfg) {
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    s_cfg = *cfg;

    static char uri[256];
    snprintf(uri, sizeof uri, "%s://%s:%d/device/control",
             cfg->use_tls ? "wss" : "ws",
             cfg->daemon_host, cfg->daemon_port);

    // Build the Authorization header once. We do not copy the JWT into a
    // BSS buffer — the JWT lives in s_cfg.bearer_jwt (which itself references
    // the provisioned credential owned by the caller). esp_websocket_client
    // only needs a single contiguous header string, so we heap-allocate
    // exactly the size required.
    if (s_auth_header) { free(s_auth_header); s_auth_header = NULL; }
    static const char kPrefix[] = "Authorization: Bearer ";
    static const char kSuffix[] = "\r\n";
    size_t jwt_len = cfg->bearer_jwt ? strlen(cfg->bearer_jwt) : 0;
    size_t hdr_len = sizeof(kPrefix) - 1 + jwt_len + sizeof(kSuffix) - 1 + 1;
    s_auth_header = (char *)malloc(hdr_len);
    if (!s_auth_header) {
        ESP_LOGE(TAG, "auth header alloc failed (%u bytes)", (unsigned)hdr_len);
        return;
    }
    snprintf(s_auth_header, hdr_len, "%s%s%s", kPrefix,
             cfg->bearer_jwt ? cfg->bearer_jwt : "", kSuffix);

    // Jittered initial reconnect: 1000–3000 ms. esp_websocket_client doubles
    // this up to network_timeout_ms (30 s) on subsequent failures, so a
    // fleet that loses power simultaneously will not synchronise its
    // reconnect attempts. Cap is bounded by network_timeout_ms below.
    const int kReconnectMinMs = 1000;
    const int kReconnectMaxMs = 3000;
    int reconnect_ms = kReconnectMinMs +
        (int)(esp_random() % (uint32_t)(kReconnectMaxMs - kReconnectMinMs + 1));

    esp_websocket_client_config_t wsc = {
        .uri = uri,
        .headers = s_auth_header,
        .reconnect_timeout_ms = reconnect_ms, // jittered initial; client doubles up to network_timeout_ms
        .network_timeout_ms = 30000,          // upper bound on backoff (spec/12)
        .ping_interval_sec = 20,
        .pingpong_timeout_sec = 10,
        .buffer_size = 4096,  // a timers frame carries every timer's label
        .disable_auto_reconnect = false,
        // Match the audio WSS: the default 4 KB websocket_task stack is tight
        // once the inbound handler decodes a session_start frame (which now
        // carries a ~350-byte voice-token JWT). 8 KB is safe headroom.
        .task_stack = 8192,
        .crt_bundle_attach = patch_tls_attach,
    };
    s_ws = esp_websocket_client_init(&wsc);
    if (!s_ws) {
        ESP_LOGE(TAG, "control ws init failed");
        return;
    }
    esp_websocket_register_events(s_ws, WEBSOCKET_EVENT_ANY, on_event, NULL);
    ESP_ERROR_CHECK(esp_websocket_client_start(s_ws));
    ESP_LOGI(TAG, "control ws started uri=%s", uri);
    static bool supervisor_started = false;
    if (!supervisor_started) {
        supervisor_started = true;
        xTaskCreate(supervisor_task, "patch-ctl-sup", 3072, NULL, 3, NULL);
    }
}

bool patch_control_send_wake_detected(void) {
    char buf[64]; size_t n = 0;
    if (pcf_encode_wake_detected(buf, sizeof buf, &n) != PCF_OK) return false;
    return send_text_frame(buf, n);
}

bool patch_control_send_session_end(pcf_session_end_reason_t reason) {
    char buf[128]; size_t n = 0;
    if (pcf_encode_session_end(buf, sizeof buf, &n, reason) != PCF_OK) return false;
    return send_text_frame(buf, n);
}

bool patch_control_send_ring_accepted(void) {
    char buf[64]; size_t n = 0;
    if (pcf_encode_ring_accepted(buf, sizeof buf, &n) != PCF_OK) return false;
    return send_text_frame(buf, n);
}

bool patch_control_send_ring_dismissed(void) {
    char buf[64]; size_t n = 0;
    if (pcf_encode_ring_dismissed(buf, sizeof buf, &n) != PCF_OK) return false;
    return send_text_frame(buf, n);
}

bool patch_control_send_mute_changed(bool muted) {
    char buf[64]; size_t n = 0;
    if (pcf_encode_mute_changed(buf, sizeof buf, &n, muted) != PCF_OK) return false;
    return send_text_frame(buf, n);
}

bool patch_control_send_timer_stopped(const char *timer_id) {
    char buf[128]; size_t n = 0;
    if (pcf_encode_timer_stopped(buf, sizeof buf, &n, timer_id) != PCF_OK) return false;
    return send_text_frame(buf, n);
}

bool patch_control_send_diag_result(const char *id, bool ok, const char *output,
                                    const char *audio_b64, bool more) {
    // Sized from the payload: diag output and audio chunks are a few KB, and
    // JSON escaping at most doubles the output (\uXXXX only for raw control bytes).
    size_t cap = 160 + strlen(id) + 6 * strlen(output) + (audio_b64 ? strlen(audio_b64) : 0);
    char *buf = (char *)heap_caps_malloc(cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) {
        ESP_LOGE(TAG, "diag_result alloc failed (%u bytes)", (unsigned)cap);
        return false;
    }
    size_t n = 0;
    pcf_status_t st = pcf_encode_diag_result(buf, cap, &n, id, ok, output, audio_b64, more);
    bool sent = false;
    if (st != PCF_OK) {
        ESP_LOGE(TAG, "encode diag_result failed: %d", (int)st);
    } else if (s_ws && esp_websocket_client_is_connected(s_ws)) {
        sent = esp_websocket_client_send_text(s_ws, buf, n, pdMS_TO_TICKS(5000)) >= 0;
    }
    free(buf);
    return sent;
}

bool patch_control_is_linked(void) {
    return s_linked;
}
