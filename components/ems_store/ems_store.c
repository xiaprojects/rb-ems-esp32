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
#include "ems_store.h"

#include "ems_platform.h"
#include "ems_store_core.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static ems_store_core_t s_core;
static SemaphoreHandle_t s_mu;

static bool lock(void) {
    return s_mu != NULL && xSemaphoreTake(s_mu, pdMS_TO_TICKS(20)) == pdTRUE;
}

static void unlock(void) {
    xSemaphoreGive(s_mu);
}

void ems_store_init(const ems_config_t *cfg) {
    if (s_mu == NULL) {
        s_mu = xSemaphoreCreateMutex();
    }
    ems_store_core_init(&s_core, cfg);
}

void ems_store_publish(uint8_t ch, float value, ems_status_t st) {
    if (lock()) {
        ems_store_core_publish(&s_core, ch, value, st, ems_now_ms());
        unlock();
    }
}

void ems_store_publish_cb(void *ctx, uint8_t ch, float value, ems_status_t st) {
    (void)ctx;
    ems_store_publish(ch, value, st);
}

void ems_store_touch(uint8_t ch) {
    if (lock()) {
        ems_store_core_touch(&s_core, ch, ems_now_ms());
        unlock();
    }
}

void ems_store_set_stale(uint8_t ch, uint32_t stale_ms) {
    if (lock()) {
        ems_store_core_set_stale(&s_core, ch, stale_ms);
        unlock();
    }
}

size_t ems_store_take_dirty(uint32_t consumer, ems_proto_item_t *out, size_t max) {
    size_t n = 0;
    if (lock()) {
        n = ems_store_core_take_dirty(&s_core, consumer, ems_now_ms(), out, max);
        unlock();
    }
    return n;
}

size_t ems_store_snapshot(uint32_t clear_consumer, ems_proto_item_t *out, size_t max) {
    size_t n = 0;
    if (lock()) {
        n = ems_store_core_snapshot(&s_core, clear_consumer, ems_now_ms(), out, max);
        unlock();
    }
    return n;
}
