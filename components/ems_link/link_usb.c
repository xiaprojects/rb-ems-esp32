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

#include "driver/usb_serial_jtag.h"
#include "ems_link.h"
#include "link_internal.h"
#include "ems_platform.h"
#include "ems_store.h"
#include "ems_usb_sched.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "usb";

#define TICK_MS 250
#define WRITE_TIMEOUT_MS 20
#define READ_TIMEOUT_MS 50

static const ems_config_t *s_cfg;
static ems_usb_sched_t s_sched;
static ems_proto_item_t s_items[EMS_MAX_CH]; /* static: keeps the task stack small */
static volatile bool s_connected;

/* REQ-USB-031: bounded write. A disconnected host is not an error: lines are simply not sent. */
static size_t usb_write(void *ctx, const uint8_t *buf, size_t len) {
    (void)ctx;
    if (!s_connected) {
        return len;
    }
    int w = usb_serial_jtag_write_bytes(buf, len, pdMS_TO_TICKS(WRITE_TIMEOUT_MS));
    return w < 0 ? 0 : (size_t)w;
}

static void link_usb_task(void *arg) {
    (void)arg;
    int wdt = ems_wdt_register("link_usb");
    uint8_t rx[64];
    uint32_t tick_at = ems_now_ms();
    uint32_t last_diag = 0;
    bool was_healthy = false;
    for (;;) {
        /* RX phase: reads never block longer than READ_TIMEOUT_MS (REQ-USB-032) */
        for (;;) {
            uint32_t now = ems_now_ms();
            int32_t left = (int32_t)(tick_at + TICK_MS - now);
            if (left <= 0) {
                break;
            }
            uint32_t to = left < READ_TIMEOUT_MS ? (uint32_t)left : READ_TIMEOUT_MS;
            int n = usb_serial_jtag_read_bytes(rx, sizeof rx, pdMS_TO_TICKS(to));
            if (n > 0) {
                ems_usb_sched_rx(&s_sched, rx, (size_t)n, ems_now_ms());
            }
            ems_wdt_feed(wdt);
        }
        tick_at += TICK_MS;
        if ((int32_t)(ems_now_ms() - tick_at) > 2 * TICK_MS) {
            tick_at = ems_now_ms(); /* fell far behind: do not burst */
        }

        uint32_t now = ems_now_ms();
        s_connected = usb_serial_jtag_is_connected();
        bool healthy = ems_usb_sched_healthy(&s_sched, now, s_connected);
        link_manager_set_health(EMS_LINK_USB, healthy);
        if (healthy != was_healthy) {
            was_healthy = healthy;
            ESP_LOGI(TAG, "link %s", healthy ? "healthy" : "unhealthy");
        }

        char kind = ems_usb_sched_next_kind(&s_sched);
        size_t n = (kind == 's') ? ems_store_snapshot(EMS_CONS_USB, s_items, EMS_MAX_CH)
                                 : ems_store_take_dirty(EMS_CONS_USB, s_items, EMS_MAX_CH);
        ems_hb_info_t hb = {.node = (uint8_t)s_cfg->node_id,
                            .fw = EMS_FW_VERSION "+" EMS_FW_BUILD,
                            .up_s = now / 1000,
                            .wifi = link_manager_reported(EMS_LINK_WIFI),
                            .ble = link_manager_reported(EMS_LINK_BLE),
                            .cfg_err = ems_platform_cfg_err()};
        uint32_t drops = s_sched.tx_drop;
        ems_usb_sched_tick(&s_sched, now, s_items, n, &hb);
        if (s_sched.tx_drop != drops && ems_log_ratelimit(&last_diag, 10000)) {
            ESP_LOGW(TAG, "host not reading: %lu lines dropped", (unsigned long)s_sched.tx_drop);
        }
        ems_wdt_feed(wdt);
    }
}

void link_usb_start(const ems_config_t *cfg) {
    s_cfg = cfg;
    if (cfg->usb.enabled) {
        usb_serial_jtag_driver_config_t uc = {.tx_buffer_size = 4096, .rx_buffer_size = 512};
        esp_err_t e = usb_serial_jtag_driver_install(&uc);
        if (e != ESP_OK) {
            ESP_LOGE(TAG, "driver install failed (%d)", (int)e);
        } else {
            ems_usb_sched_init(&s_sched, cfg->usb.hb_timeout_ms, usb_write, NULL);
            xTaskCreatePinnedToCore(link_usb_task, "link_usb", 4096, NULL, 5, NULL, 0);
        }
    }
}
