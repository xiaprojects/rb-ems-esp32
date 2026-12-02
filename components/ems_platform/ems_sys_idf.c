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
#include "ems_sys.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/timers.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "sys";

#define VALIDATION_MS 60000

static const char *s_rst = "unknown";
static uint32_t s_wdt;

static const char *reason_text(esp_reset_reason_t r, int *cls) {
    *cls = 0;
    switch (r) {
    case ESP_RST_POWERON:
        return "poweron";
    case ESP_RST_EXT:
        return "ext";
    case ESP_RST_SW:
        return "sw";
    case ESP_RST_PANIC:
        return "panic";
    case ESP_RST_INT_WDT:
        *cls = 2;
        return "int_wdt";
    case ESP_RST_TASK_WDT:
        *cls = 1;
        return "task_wdt";
    case ESP_RST_WDT:
        *cls = 3;
        return "wdt";
    case ESP_RST_DEEPSLEEP:
        return "deepsleep";
    case ESP_RST_BROWNOUT:
        *cls = 4;
        return "brownout";
    case ESP_RST_SDIO:
        return "sdio";
    case ESP_RST_USB:
        return "usb";
    case ESP_RST_JTAG:
        return "jtag";
    case ESP_RST_EFUSE:
        return "efuse";
    case ESP_RST_PWR_GLITCH:
        return "pwr_glitch";
    case ESP_RST_CPU_LOCKUP:
        return "cpu_lockup";
    default:
        return "unknown";
    }
}

static void wdt_counter_store(uint32_t v) {
    nvs_handle_t h;
    if (nvs_open("ems", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u32(h, "wdt_resets", v);
        nvs_commit(h);
        nvs_close(h);
    }
}

void ems_sys_init(void) {
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        e = nvs_flash_init();
    }
    int cls;
    s_rst = reason_text(esp_reset_reason(), &cls);
    if (e != ESP_OK) {
        ESP_LOGW(TAG, "NVS init failed (%d): no reset counter", (int)e);
        return;
    }
    nvs_handle_t h;
    uint32_t v = 0;
    if (nvs_open("ems", NVS_READWRITE, &h) == ESP_OK) {
        nvs_get_u32(h, "wdt_resets", &v);
        nvs_close(h);
    }
    if (ems_sys_reset_is_wdt(cls)) {
        v++;
        wdt_counter_store(v);
        ESP_LOGW(TAG, "reset reason %s: %lu WDT/brown-out resets since the image was validated",
                 s_rst, (unsigned long)v);
    }
    s_wdt = v;
}

const char *ems_sys_reset_reason_str(void) {
    return s_rst;
}

uint32_t ems_sys_wdt_resets(void) {
    return s_wdt;
}

static void validation_cb(TimerHandle_t t) {
    (void)t;
    bool ok = ems_sys_image_ok(ems_wdt_fed_mask(), ems_wdt_expected_mask(), ems_platform_cfg_err());
    if (ok) {
        ESP_LOGI(TAG, "image validated");
        esp_ota_mark_app_valid_cancel_rollback();
        s_wdt = 0;
        wdt_counter_store(0);
    } else {
        ESP_LOGE(TAG,
                 "image not healthy after 60 s (fed 0x%lx, expected 0x%lx, cfgErr %d): "
                 "rolling back",
                 (unsigned long)ems_wdt_fed_mask(), (unsigned long)ems_wdt_expected_mask(),
                 (int)ems_platform_cfg_err());
        esp_ota_mark_app_invalid_rollback_and_reboot();
    }
}

void ems_sys_start_validation(void) {
    esp_ota_img_states_t st;
    const esp_partition_t *p = esp_ota_get_running_partition();
    if (p == NULL || esp_ota_get_state_partition(p, &st) != ESP_OK ||
        st != ESP_OTA_IMG_PENDING_VERIFY) {
        return;
    }
    ESP_LOGI(TAG, "new image pending verification: validating in %d s", VALIDATION_MS / 1000);
    ems_wdt_clear_fed();
    TimerHandle_t t =
        xTimerCreate("validate", pdMS_TO_TICKS(VALIDATION_MS), pdFALSE, NULL, validation_cb);
    if (t == NULL || xTimerStart(t, 0) != pdPASS) {
        ESP_LOGE(TAG, "validation timer failed: rolling back");
        esp_ota_mark_app_invalid_rollback_and_reboot();
    }
}
