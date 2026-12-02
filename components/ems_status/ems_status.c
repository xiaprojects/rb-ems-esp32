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
#include "ems_status.h"

#include "driver/gpio.h"
#include "ems_led.h"
#include "ems_link.h"
#include "ems_platform.h"
#include "ems_store.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "status";
#define LED_GPIO 48
#define DIAG_PERIOD_TICKS 600 /* 60 s of 100 ms ticks */

static bool s_led;
static ems_proto_item_t s_items[EMS_MAX_CH];

static bool any_fault(void) {
    size_t n = ems_store_snapshot(0, s_items, EMS_MAX_CH);
    for (size_t i = 0; i < n; i++) {
        if (s_items[i].st == EMS_ST_FAULT) {
            return true;
        }
    }
    return false;
}

static void status_task(void *arg) {
    (void)arg;
    int wdt = ems_wdt_register("status");
    uint32_t tick = 0;
    bool fault = false;
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        if ((tick % 10) == 0) {
            fault = any_fault(); /* once a second is plenty for a LED */
        }
        ems_led_pattern_t p =
            ems_led_pattern(link_manager_any_healthy(), ems_platform_cfg_err(), fault);
        if (s_led) {
            gpio_set_level(LED_GPIO, ems_led_level(p, tick) ? 1 : 0);
        }
        if (tick > 0 && (tick % DIAG_PERIOD_TICKS) == 0) {
            ems_diag_log(); /* AC5 */
        }
        tick++;
        ems_wdt_feed(wdt);
        vTaskDelayUntil(&last, pdMS_TO_TICKS(100));
    }
}

void ems_status_start(const ems_config_t *cfg) {
    bool used = false;
    for (int i = 0; i < cfg->n_tc; i++) {
        used = used || cfg->tc[i].gpio == LED_GPIO;
    }
    used = used || (cfg->rpm.present && cfg->rpm.gpio == LED_GPIO);
    for (int i = 0; i < cfg->n_disc; i++) {
        used = used || cfg->disc[i].gpio == LED_GPIO;
    }
    if (used) {
        ESP_LOGW(TAG, "GPIO %d used by the config: no status LED", LED_GPIO);
    } else {
        gpio_config_t io = {.pin_bit_mask = 1ULL << LED_GPIO, .mode = GPIO_MODE_OUTPUT};
        gpio_config(&io);
        s_led = true;
    }
    xTaskCreatePinnedToCore(status_task, "status", 3072, NULL, 2, NULL, 0);
}
