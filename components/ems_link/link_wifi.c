/*
        This file is part of RB.

        Copyright (C) 2023 XIAPROJECTS SRL

        This program is free software: you can redistribute it and/or modify
        it under the terms of the GNU Affero General Public License as published
        by the Free Software Foundation, version 3.

        This program is distributed in the hope that it will be useful,
        but WITHOUT ANY WARRANTY; without even the implied warranty of
        MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
        GNU Affero General Public License for more details.

        You should have received a copy of the GNU Affero General Public License
        along with this program. If not, see <https://www.gnu.org/licenses/>.

        This source is part of the project RB:
        01 -> Display with Synthetic vision, Autopilot and ADSB
        02 -> Display with SixPack
        03 -> Display with Autopilot, ADSB, Radio, Flight Computer
        04 -> Display with EMS: Engine monitoring system
        05 -> Display with Stratux BLE Traffic
        06 -> Display with Android 6.25" 7" 8" 10" 10.2"
        07 -> Display with Stratux BLE Traffic composed by RB-05 + RB-03 in the same box

        Community edition will be free for all builders and personal use as defined by the licensing
   model Dual licensing for commercial agreement is available Please join Discord community
*/
#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "ems_alert.h"
#include "ems_linkpolicy.h"
#include "ems_link.h"
#include "ems_platform.h"
#include "ems_store.h"
#include "ems_wifi_sched.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "link_internal.h"
#include "nvs_flash.h"

static const char *TAG = "wifi";

#define TICK_MS 250
#define HTTP_TIMEOUT_MS 1000

static const ems_config_t *s_cfg;
static esp_http_client_handle_t s_data_client, s_alert_client;
static char s_resp[96];
static size_t s_resp_len;
static volatile bool s_assoc;
static volatile bool s_connecting;
static uint32_t s_backoff_ms;
static uint32_t s_next_try_ms;
static ems_wifi_sched_t s_sched;
static ems_alert_tracker_t s_alerts;
static bool s_alerts_on;
static ems_proto_item_t s_items[EMS_MAX_CH];
static const char *s_title[EMS_MAX_CH]; /* channels that raise probe alerts (TC and ADC) */

static esp_err_t http_evt(esp_http_client_event_t *e) {
    if (e->event_id == HTTP_EVENT_ON_DATA && e->data != NULL) {
        size_t n = (size_t)e->data_len;
        if (s_resp_len + n >= sizeof s_resp) {
            n = sizeof s_resp - 1 - s_resp_len;
        }
        memcpy(s_resp + s_resp_len, e->data, n);
        s_resp_len += n;
        s_resp[s_resp_len] = '\0';
    }
    return ESP_OK;
}

/* One POST, REQ-GEN-005: 1 s timeout, so an unreachable RB-01 only delays this task. */
static ems_err_t http_post(esp_http_client_handle_t c, const char *body, int *status) {
    s_resp_len = 0;
    s_resp[0] = '\0';
    esp_http_client_set_header(c, "Content-Type", "application/json");
    esp_http_client_set_post_field(c, body, (int)strlen(body));
    if (esp_http_client_perform(c) != ESP_OK) {
        return EMS_ERR_BUS;
    }
    *status = esp_http_client_get_status_code(c);
    return EMS_OK;
}

static ems_err_t data_post(void *ctx, const char *body, int *status) {
    (void)ctx;
    return http_post(s_data_client, body, status);
}

static ems_err_t alert_post(void *ctx, const char *json, int *status, int *id, bool *has_id) {
    (void)ctx;
    *has_id = false;
    ems_err_t e = http_post(s_alert_client, json, status);
    if (e == EMS_OK && *status == 200) {
        cJSON *root = cJSON_Parse(s_resp);
        const cJSON *i = root != NULL ? cJSON_GetObjectItemCaseSensitive(root, "Id") : NULL;
        if (cJSON_IsNumber(i)) {
            *id = (int)i->valuedouble;
            *has_id = true;
        }
        cJSON_Delete(root);
    }
    return e;
}

static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    (void)data;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        s_connecting = true;
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_assoc = false;
        s_connecting = false;
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        s_assoc = true;
        s_connecting = false;
        s_backoff_ms = 0;
        ESP_LOGI(TAG, "associated");
    }
}

/* REQ AC8: exponential back-off 1 s .. 30 s, handled from the task. */
static void reconnect_logic(uint32_t now) {
    if (s_assoc || s_connecting) {
        return;
    }
    if ((int32_t)(now - s_next_try_ms) < 0) {
        return;
    }
    s_backoff_ms = ems_backoff_next_ms(s_backoff_ms);
    s_next_try_ms = now + s_backoff_ms;
    s_connecting = true;
    if (esp_wifi_connect() != ESP_OK) {
        s_connecting = false;
    }
}

static void feed_alerts(void) {
    size_t n = ems_store_snapshot(0, s_items, EMS_MAX_CH);
    for (size_t i = 0; i < n; i++) {
        const ems_proto_item_t *it = &s_items[i];
        if (s_title[it->ch] == NULL) {
            continue;
        }
        if (it->st == EMS_ST_FAULT) {
            ems_alert_failure(&s_alerts, it->ch, it->name, s_title[it->ch]);
        } else if (it->st == EMS_ST_OK) {
            ems_alert_success(&s_alerts, it->ch, it->name);
        }
    }
}

static void link_wifi_task(void *arg) {
    (void)arg;
    int wdt = ems_wdt_register("link_wifi");
    bool active = false;
    uint32_t last_alert = 0;
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        uint32_t now = ems_now_ms();
        reconnect_logic(now);
        link_manager_set_health(EMS_LINK_WIFI, s_assoc);
        bool want = s_assoc && link_manager_should_send(EMS_LINK_WIFI);
        if (want) {
            if (!active) {
                active = true;
                ESP_LOGI(TAG, "active link");
            }
            size_t n = ems_store_snapshot(0, s_items, EMS_MAX_CH);
            ems_wifi_sched_tick(&s_sched, now, s_items, n);
            if (s_alerts_on && (uint32_t)(now - last_alert) >= 1000u) {
                last_alert = now;
                feed_alerts();
            }
        } else if (active) {
            active = false;
            ESP_LOGI(TAG, "no longer the active link: ending open alerts");
            ems_alert_end_all(&s_alerts); /* AC5: the bridge owns the alerts again */
        }
        link_manager_set_reported(EMS_LINK_WIFI, ems_wifi_sched_healthy(&s_sched, now));
        ems_wdt_feed(wdt);
        vTaskDelayUntil(&last, pdMS_TO_TICKS(TICK_MS));
    }
}

void link_wifi_start(const ems_config_t *cfg) {
    if (!cfg->wifi.enabled) {
        return; /* REQ-GEN-012 */
    }
    if (cfg->wifi.ssid[0] == '\0') {
        ESP_LOGW(TAG, "wifi.enabled but ssid is empty: WiFi not started"); /* REQ-WIFI-001 */
        return;
    }
    s_cfg = cfg;
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        e = nvs_flash_init();
    }
    ESP_ERROR_CHECK_WITHOUT_ABORT(e);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t ic = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&ic));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL));
    wifi_config_t wc = {0};
    strlcpy((char *)wc.sta.ssid, cfg->wifi.ssid, sizeof wc.sta.ssid);
    strlcpy((char *)wc.sta.password, cfg->wifi.psk, sizeof wc.sta.password);
    wc.sta.threshold.authmode = cfg->wifi.psk[0] != '\0' ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));

    esp_http_client_config_t dc = {.url = cfg->url,
                                   .method = HTTP_METHOD_POST,
                                   .timeout_ms = HTTP_TIMEOUT_MS,
                                   .keep_alive_enable = true,
                                   .event_handler = http_evt};
    s_data_client = esp_http_client_init(&dc);
    static char alert_url[128];
    s_alerts_on = ems_alert_setup(&s_alerts, cfg->alert_url, cfg->url, cfg->alert_after_failures,
                                  alert_post, NULL, alert_url, sizeof alert_url);
    if (s_alerts_on) {
        esp_http_client_config_t ac = {.url = alert_url,
                                       .method = HTTP_METHOD_POST,
                                       .timeout_ms = HTTP_TIMEOUT_MS,
                                       .keep_alive_enable = true,
                                       .event_handler = http_evt};
        s_alert_client = esp_http_client_init(&ac);
        ESP_LOGI(TAG, "probe alerts: %s after %d failures", alert_url, cfg->alert_after_failures);
    }
    for (int i = 0; i < cfg->n_tc; i++) {
        s_title[cfg->tc[i].id.ch] = cfg->tc[i].id.title;
    }
    for (int i = 0; i < cfg->n_adc; i++) {
        s_title[cfg->adc[i].id.ch] = cfg->adc[i].id.title;
    }
    int rpm_ch = (cfg->rpm.present && cfg->rpm.id.enabled) ? cfg->rpm.id.ch : -1;
    ems_wifi_sched_init(&s_sched, data_post, NULL, rpm_ch, cfg->rpm.mindelta, cfg->rpm.maxgap_ms);
    ESP_ERROR_CHECK(esp_wifi_start());
    xTaskCreatePinnedToCore(link_wifi_task, "link_wifi", 6144, NULL, 4, NULL, 0);
}
