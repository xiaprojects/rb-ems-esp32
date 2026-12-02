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
#include "ems_adc.h"

#include <string.h>

#include "driver/i2c_master.h"
#include "ems_adc_cycle.h"
#include "ems_platform.h"
#include "ems_store.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "adc";

#define XFER_TIMEOUT_MS 50
#define BUS_RESET_AFTER 3

typedef struct {
    uint8_t addr;
    i2c_master_dev_handle_t h;
    int bus_errors; /* consecutive */
    bool reset_done;
} adc_dev_t;

static struct {
    const ems_config_t *cfg;
    i2c_master_bus_handle_t bus;
    adc_dev_t dev[4]; /* 0x48..0x4B */
    ems_adc_channel_t chans[EMS_MAX_ADC];
    int cfg_idx[EMS_MAX_ADC];
    bool in_fault[EMS_MAX_ADC];
    ems_adc_cycle_t cycle;
    uint32_t period_ms;
    int wdt;
} s;

/* REQ-ADC-007: callback of ems_core, 50 ms timeouts. */
static ems_err_t adc_xfer(void *ctx, uint8_t addr, const uint8_t *w, size_t wlen, uint8_t *r,
                          size_t rlen) {
    (void)ctx;
    if (addr < 0x48 || addr > 0x4B || s.dev[addr - 0x48].h == NULL) {
        return EMS_ERR_BUS;
    }
    i2c_master_dev_handle_t h = s.dev[addr - 0x48].h;
    esp_err_t e;
    if (rlen > 0 && wlen > 0) {
        e = i2c_master_transmit_receive(h, w, wlen, r, rlen, XFER_TIMEOUT_MS);
    } else if (wlen > 0) {
        e = i2c_master_transmit(h, w, wlen, XFER_TIMEOUT_MS);
    } else {
        e = i2c_master_receive(h, r, rlen, XFER_TIMEOUT_MS);
    }
    return e == ESP_OK ? EMS_OK : EMS_ERR_BUS;
}

/* Per-channel log (entry / recovery only) and bus recovery after 3 BUS errors in a row. */
static void adc_event(void *ctx, size_t idx, ems_err_t err) {
    (void)ctx;
    const ems_adc_cfg_t *c = &s.cfg->adc[s.cfg_idx[idx]];
    adc_dev_t *d = &s.dev[c->addr - 0x48];
    if (err != EMS_OK && !s.in_fault[idx]) {
        s.in_fault[idx] = true;
        ESP_LOGW(TAG, "%s (ch %u): FAULT: %s", c->id.name, c->id.ch, ems_err_str(err));
    } else if (err == EMS_OK && s.in_fault[idx]) {
        s.in_fault[idx] = false;
        ESP_LOGI(TAG, "%s (ch %u): recovered", c->id.name, c->id.ch);
    }
    if (err == EMS_ERR_BUS) {
        if (++d->bus_errors >= BUS_RESET_AFTER && !d->reset_done) {
            d->reset_done = true; /* once per streak */
            esp_err_t e = i2c_master_bus_reset(s.bus);
            ESP_LOGW(TAG, "0x%02X: %d bus errors in a row, bus reset (%d)", d->addr, d->bus_errors,
                     (int)e);
        }
    } else if (err == EMS_OK) {
        d->bus_errors = 0;
        d->reset_done = false;
    }
    ems_wdt_feed(s.wdt);
}

static void adc_task(void *arg) {
    (void)arg;
    s.wdt = ems_wdt_register("adc");
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        ems_adc_cycle_run(&s.cycle, ems_store_publish_cb, NULL);
        ems_wdt_feed(s.wdt);
        vTaskDelayUntil(&last, pdMS_TO_TICKS(s.period_ms));
    }
}

void ems_adc_start(const ems_config_t *cfg) {
    memset(&s, 0, sizeof s);
    s.cfg = cfg;
    size_t n = 0;
    for (int i = 0; i < cfg->n_adc; i++) {
        const ems_adc_cfg_t *a = &cfg->adc[i];
        if (!a->id.enabled) {
            continue;
        }
        s.cfg_idx[n] = i;
        s.chans[n] = (ems_adc_channel_t){.enabled = true,
                                         .ch = a->id.ch,
                                         .opts = {.addr = a->addr,
                                                  .channel = a->channel,
                                                  .channel_neg = a->channel_neg,
                                                  .gain_mv = a->gain_mv,
                                                  .dr_sps = a->dr_sps,
                                                  .clamp0 = a->channel_neg < 0},
                                         .r0 = a->r0,
                                         .r0_offset = a->r0_offset,
                                         .vt = a->vt,
                                         .average_level = a->average_level};
        n++;
    }
    if (n == 0 || cfg->n_i2c == 0) {
        return; /* REQ-GEN-012 */
    }
    const ems_i2c_cfg_t *ic = &cfg->i2c[0];
    i2c_master_bus_config_t bc = {.i2c_port = I2C_NUM_0,
                                  .sda_io_num = ic->sda,
                                  .scl_io_num = ic->scl,
                                  .clk_source = I2C_CLK_SRC_DEFAULT,
                                  .glitch_ignore_cnt = 7,
                                  .flags.enable_internal_pullup = false};
    if (i2c_new_master_bus(&bc, &s.bus) != ESP_OK) {
        ESP_LOGE(TAG, "i2c_new_master_bus failed: ADC channels stay FAULT");
        return;
    }
    for (size_t i = 0; i < n; i++) {
        uint8_t addr = s.chans[i].opts.addr;
        adc_dev_t *d = &s.dev[addr - 0x48];
        if (d->h != NULL) {
            continue;
        }
        i2c_device_config_t dc = {.dev_addr_length = I2C_ADDR_BIT_LEN_7,
                                  .device_address = addr,
                                  .scl_speed_hz = ic->speed_hz};
        d->addr = addr;
        if (i2c_master_bus_add_device(s.bus, &dc, &d->h) != ESP_OK) {
            ESP_LOGE(TAG, "add device 0x%02X failed", addr);
        }
    }
    s.cycle = (ems_adc_cycle_t){.chans = s.chans,
                                .n = n,
                                .bus = {.xfer = adc_xfer, .ctx = NULL, .clk = ems_clock()},
                                .event = adc_event};
    uint32_t min_ms = ems_adc_cycle_min_period_ms(&s.cycle);
    s.period_ms = min_ms > 1000 ? min_ms : 1000;
    if (min_ms > 1000) {
        ESP_LOGW(TAG, "%u channels need %lu ms per cycle: period stretched from 1000 ms",
                 (unsigned)n, (unsigned long)min_ms);
    }
    for (size_t i = 0; i < n; i++) {
        uint32_t stale = 3 * s.period_ms;
        ems_store_set_stale(s.chans[i].ch, stale < 3000 ? 3000 : stale);
    }
    xTaskCreatePinnedToCore(adc_task, "adc", 4096, NULL, 6, NULL, 1);
    ESP_LOGI(TAG, "%u channels, period %lu ms", (unsigned)n, (unsigned long)s.period_ms);
}
