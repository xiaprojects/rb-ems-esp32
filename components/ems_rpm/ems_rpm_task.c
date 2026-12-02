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
#include "ems_rpm_task.h"

#include "driver/gpio.h"
#include "driver/pulse_cnt.h"
#include "ems_platform.h"
#include "ems_rpm.h"
#include "ems_store.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "rpm";

static const ems_rpm_cfg_t *s_cfg;
static pcnt_unit_handle_t s_unit;
static volatile int s_latest;
static volatile bool s_have;

/* REQ-RPM-002 */
static bool pcnt_setup(const ems_rpm_cfg_t *c) {
    gpio_config_t io = {.pin_bit_mask = 1ULL << c->gpio,
                        .mode = GPIO_MODE_INPUT,
                        .pull_up_en =
                            GPIO_PULLUP_DISABLE, /* REQ-RPM-003: front-end has a pull-up */
                        .pull_down_en = GPIO_PULLDOWN_DISABLE};
    if (gpio_config(&io) != ESP_OK) {
        return false;
    }
    pcnt_unit_config_t uc = {.low_limit = -32768, .high_limit = 32767, .flags.accum_count = 1};
    if (pcnt_new_unit(&uc, &s_unit) != ESP_OK) {
        return false;
    }
    if (pcnt_unit_add_watch_point(s_unit, 32767) != ESP_OK ||
        pcnt_unit_add_watch_point(s_unit, -32768) != ESP_OK) {
        return false;
    }
    pcnt_glitch_filter_config_t gf = {.max_glitch_ns = c->glitch_ns};
    if (pcnt_unit_set_glitch_filter(s_unit, &gf) != ESP_OK) {
        return false;
    }
    pcnt_chan_config_t cc = {.edge_gpio_num = c->gpio, .level_gpio_num = -1};
    pcnt_channel_handle_t ch;
    if (pcnt_new_channel(s_unit, &cc, &ch) != ESP_OK) {
        return false;
    }
    esp_err_t e = c->edge_rising
                      ? pcnt_channel_set_edge_action(ch, PCNT_CHANNEL_EDGE_ACTION_INCREASE,
                                                     PCNT_CHANNEL_EDGE_ACTION_HOLD)
                      : pcnt_channel_set_edge_action(ch, PCNT_CHANNEL_EDGE_ACTION_HOLD,
                                                     PCNT_CHANNEL_EDGE_ACTION_INCREASE);
    if (e != ESP_OK) {
        return false;
    }
    return pcnt_unit_enable(s_unit) == ESP_OK && pcnt_unit_clear_count(s_unit) == ESP_OK &&
           pcnt_unit_start(s_unit) == ESP_OK;
}

static void rpm_task(void *arg) {
    (void)arg;
    const ems_rpm_cfg_t *c = s_cfg;
    int wdt = ems_wdt_register("rpm");
    bool ok = pcnt_setup(c);
    if (!ok) {
        ESP_LOGE(TAG, "PCNT set-up failed: %s stays FAULT", c->id.name);
    }
    ems_rpm_t r = {.ppr = c->ppr, .window_ms = c->window_ms, .alpha = c->alpha};
    uint32_t max_pulses = ems_rpm_max_pulses(&r);
    int prev = 0;
    uint32_t last_log = 0;
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(c->window_ms));
        if (!ok) {
            ems_store_publish(c->id.ch, 0.0f, EMS_ST_FAULT);
        } else {
            int now = 0;
            if (pcnt_unit_get_count(s_unit, &now) != ESP_OK) {
                ems_store_publish(c->id.ch, 0.0f, EMS_ST_FAULT);
            } else {
                uint32_t pulses = ems_rpm_pulse_delta(now, prev); /* REQ-RPM-004 */
                prev = now;
                if (pulses > max_pulses) { /* REQ-RPM-005 */
                    ems_store_publish(c->id.ch, 0.0f, EMS_ST_FAULT);
                    if (ems_log_ratelimit(&last_log, 10000)) {
                        ESP_LOGW(TAG, "%lu pulses in one window exceed %d RPM: noise or wrong ppr",
                                 (unsigned long)pulses, EMS_RPM_SANITY_MAX);
                    }
                } else {
                    int rpm = ems_rpm_update(&r, pulses, NULL);
                    s_latest = rpm;
                    s_have = true;
                    ems_store_publish(c->id.ch, (float)rpm, EMS_ST_OK);
                }
            }
        }
        ems_wdt_feed(wdt);
    }
}

bool ems_rpm_latest(int *rpm) {
    if (!s_have) {
        return false;
    }
    *rpm = s_latest;
    return true;
}

void ems_rpm_start(const ems_config_t *cfg) {
    if (!cfg->rpm.present || !cfg->rpm.id.enabled) {
        return; /* REQ-GEN-012 */
    }
    s_cfg = &cfg->rpm;
    xTaskCreatePinnedToCore(rpm_task, "rpm", 3072, NULL, 8, NULL, 1);
}
