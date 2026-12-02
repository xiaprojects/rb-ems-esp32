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
#include "ems_platform.h"

#include "esp_log.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "plat";

static volatile uint32_t s_expected;
static volatile uint32_t s_fed;
static volatile bool s_cfg_err;
static int s_count;
static TaskHandle_t s_task[32];
static const char *s_task_name[32];

uint32_t ems_now_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void clk_delay(void *ctx, uint32_t ms) {
    (void)ctx;
    vTaskDelay(pdMS_TO_TICKS(ms) > 0 ? pdMS_TO_TICKS(ms) : 1);
}

static uint32_t clk_now(void *ctx) {
    (void)ctx;
    return ems_now_ms();
}

const ems_clock_t *ems_clock(void) {
    static const ems_clock_t c = {.delay_ms = clk_delay, .now_ms = clk_now, .ctx = NULL};
    return &c;
}

int ems_wdt_register(const char *name) {
    if (s_count >= 32) {
        return -1;
    }
    int id = __atomic_fetch_add(&s_count, 1, __ATOMIC_SEQ_CST);
    if (id >= 32) {
        return -1;
    }
    s_task[id] = xTaskGetCurrentTaskHandle();
    s_task_name[id] = name;
    esp_err_t e = esp_task_wdt_add(NULL);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "%s: wdt add failed (%d)", name, (int)e);
    }
    __atomic_fetch_or(&s_expected, 1u << id, __ATOMIC_SEQ_CST);
    return id;
}

void ems_wdt_feed(int id) {
    (void)esp_task_wdt_reset();
    if (id >= 0) {
        __atomic_fetch_or(&s_fed, 1u << id, __ATOMIC_SEQ_CST);
    }
}

uint32_t ems_wdt_expected_mask(void) {
    return s_expected;
}

uint32_t ems_wdt_fed_mask(void) {
    return s_fed;
}

void ems_platform_set_cfg_err(bool v) {
    s_cfg_err = v;
}

bool ems_platform_cfg_err(void) {
    return s_cfg_err;
}

bool ems_log_ratelimit(uint32_t *last_ms, uint32_t interval_ms) {
    uint32_t now = ems_now_ms();
    if (*last_ms == 0 || (uint32_t)(now - *last_ms) >= interval_ms) {
        *last_ms = now ? now : 1;
        return true;
    }
    return false;
}

void ems_wdt_clear_fed(void) {
    __atomic_store_n(&s_fed, 0, __ATOMIC_SEQ_CST);
}

/* AC5: stack high-water marks (bytes in ESP-IDF) and heap, once a minute from the status task */
void ems_diag_log(void) {
    int n = s_count < 32 ? s_count : 32;
    for (int i = 0; i < n; i++) {
        if (s_task[i] == NULL) {
            continue;
        }
        UBaseType_t hwm = uxTaskGetStackHighWaterMark(s_task[i]);
        if (hwm < 512) {
            ESP_LOGW(TAG, "%s: stack high-water mark %u bytes (< 512)", s_task_name[i],
                     (unsigned)hwm);
        } else {
            ESP_LOGI(TAG, "%s: stack high-water mark %u bytes", s_task_name[i], (unsigned)hwm);
        }
    }
    ESP_LOGI(TAG, "heap free %lu, minimum free %lu", (unsigned long)esp_get_free_heap_size(),
             (unsigned long)esp_get_minimum_free_heap_size());
}
