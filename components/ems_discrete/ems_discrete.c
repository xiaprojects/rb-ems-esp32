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
#include "ems_discrete.h"

#include "driver/gpio.h"
#include "ems_debounce.h"
#include "ems_platform.h"
#include "ems_store.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "disc";

#define SAMPLE_MS 20
#define REFRESH_MS 1000

typedef struct {
    const ems_disc_cfg_t *c;
    ems_debounce_t deb;
    uint32_t last_pub_ms;
    uint32_t last_touch_ms;
} disc_t;

static disc_t s_d[EMS_MAX_DISC];
static size_t s_n;

static void disc_task(void *arg) {
    (void)arg;
    int wdt = ems_wdt_register("disc");
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        uint32_t now = ems_now_ms();
        for (size_t i = 0; i < s_n; i++) {
            disc_t *d = &s_d[i];
            int logical = ems_disc_logical(gpio_get_level(d->c->gpio), d->c->active_low);
            bool changed = ems_debounce_feed(&d->deb, logical);
            if (!d->deb.valid) {
                continue;
            }
            if (changed || ems_disc_should_publish(false, now, d->last_pub_ms, d->c->resend_ms)) {
                ems_store_publish(d->c->id.ch, (float)d->deb.stable, EMS_ST_OK); /* AC3, D3 */
                d->last_pub_ms = now;
                d->last_touch_ms = now;
                if (changed) {
                    ESP_LOGI(TAG, "%s = %d", d->c->id.name, d->deb.stable);
                }
            } else if ((uint32_t)(now - d->last_touch_ms) >= REFRESH_MS) {
                ems_store_touch(d->c->id.ch); /* REQ-DSC-002: refresh staleness only */
                d->last_touch_ms = now;
            }
        }
        ems_wdt_feed(wdt);
        vTaskDelayUntil(&last, pdMS_TO_TICKS(SAMPLE_MS));
    }
}

void ems_discrete_start(const ems_config_t *cfg) {
    s_n = 0;
    for (int i = 0; i < cfg->n_disc; i++) {
        const ems_disc_cfg_t *c = &cfg->disc[i];
        if (!c->id.enabled) {
            continue;
        }
        gpio_config_t io = {.pin_bit_mask = 1ULL << c->gpio,
                            .mode = GPIO_MODE_INPUT,
                            .pull_up_en = c->active_low ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
                            .pull_down_en =
                                c->active_low ? GPIO_PULLDOWN_DISABLE : GPIO_PULLDOWN_ENABLE,
                            .intr_type = GPIO_INTR_DISABLE}; /* REQ-DSC-003, AC5 */
        gpio_config(&io);
        s_d[s_n].c = c;
        s_d[s_n].deb = (ems_debounce_t){.n_required = (uint8_t)c->debounce};
        s_n++;
    }
    if (s_n == 0) {
        return; /* REQ-GEN-012 */
    }
    xTaskCreatePinnedToCore(disc_task, "disc", 2048, NULL, 7, NULL, 1);
}
