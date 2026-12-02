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
#include <stdlib.h>
#include <string.h>

#include "ems_adc.h"
#include "ems_config.h"
#include "ems_discrete.h"
#include "ems_link.h"
#include "ems_platform.h"
#include "ems_status.h"
#include "ems_rpm_task.h"
#include "ems_store.h"
#include "ems_tc.h"
#include "esp_app_desc.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_system.h"

static const char *TAG = "main";

extern const char cfg_default_start[] asm("_binary_ems_json_start");
extern const char cfg_default_end[] asm("_binary_ems_json_end");

#define CFG_PATH "/cfg/ems.json"
#define CFG_MAX 8192

static ems_config_t s_cfg;

/* Reads /cfg/ems.json into a heap buffer. Returns NULL when missing or unreadable. */
static char *read_cfg_file(size_t *len) {
    esp_vfs_littlefs_conf_t conf = {
        .base_path = "/cfg",
        .partition_label = "storage",
        .format_if_mount_failed = false,
        .read_only = true,
    };
    if (esp_vfs_littlefs_register(&conf) != ESP_OK) {
        ESP_LOGW(TAG, "LittleFS mount failed");
        return NULL;
    }
    char *buf = NULL;
    FILE *f = fopen(CFG_PATH, "rb");
    if (f == NULL) {
        ESP_LOGW(TAG, "%s not found", CFG_PATH);
    } else {
        buf = malloc(CFG_MAX + 1);
        if (buf != NULL) {
            size_t n = fread(buf, 1, CFG_MAX, f);
            buf[n] = '\0';
            *len = n;
            if (!feof(f)) {
                ESP_LOGW(TAG, "%s larger than %d bytes", CFG_PATH, CFG_MAX);
                free(buf);
                buf = NULL;
            }
        }
        fclose(f);
    }
    esp_vfs_littlefs_unregister("storage");
    return buf;
}

/* Boot step 2-3 of the architecture: file config, else the embedded default with cfgErr. */
static void load_config(void) {
    char err[128];
    size_t len = 0;
    char *j = read_cfg_file(&len);
    ems_err_t e = EMS_ERR_CONFIG;
    if (j != NULL) {
        e = ems_config_parse(j, len, &s_cfg, err, sizeof err);
        if (e != EMS_OK) {
            ESP_LOGE(TAG, "config rejected: %s", err);
        }
        free(j);
    }
    if (e != EMS_OK) {
        ems_platform_set_cfg_err(true);
        e = ems_config_parse(cfg_default_start, (size_t)(cfg_default_end - cfg_default_start),
                             &s_cfg, err, sizeof err);
        if (e != EMS_OK) {
            ESP_LOGE(TAG, "embedded default config invalid: %s", err);
            abort(); /* build bug */
        }
        ESP_LOGW(TAG, "using the embedded default config (cfgErr)");
    }
}

static void log_summary(const ems_config_t *c) {
    int tc = 0, adc = 0, disc = 0;
    for (int i = 0; i < c->n_tc; i++) {
        tc += c->tc[i].id.enabled ? 1 : 0;
    }
    for (int i = 0; i < c->n_adc; i++) {
        adc += c->adc[i].id.enabled ? 1 : 0;
    }
    for (int i = 0; i < c->n_disc; i++) {
        disc += c->disc[i].id.enabled ? 1 : 0;
    }
    ESP_LOGI(TAG, "config: %d TC, %d ADC, RPM %s, %d discretes; links: usb=%d wifi=%d ble=%d (%s)",
             tc, adc, (c->rpm.present && c->rpm.id.enabled) ? "yes" : "no", disc, c->usb.enabled,
             c->wifi.enabled, c->ble.enabled, c->link_mode == EMS_LINK_ALL ? "all" : "failover");
    if (c->warnings > 0) {
        ESP_LOGW(TAG, "config: %d unknown field(s) ignored", c->warnings);
    }
}

void app_main(void) {
    const esp_app_desc_t *d = esp_app_get_description();
    ESP_LOGI(TAG, "rb-ems-esp32 %s+%s, IDF %s, reset reason %d", EMS_FW_VERSION, EMS_FW_BUILD,
             d->idf_ver, (int)esp_reset_reason());
    ems_sys_init();
    load_config();
    log_summary(&s_cfg);
    ems_store_init(&s_cfg);
    ems_tc_start(&s_cfg);
    ems_adc_start(&s_cfg);
    ems_rpm_start(&s_cfg);
    ems_discrete_start(&s_cfg);
    /* further sensor tasks and the links are started by their work packages, below this line */
    ems_link_start(&s_cfg);
    ems_status_start(&s_cfg);
    ems_sys_start_validation();
}
