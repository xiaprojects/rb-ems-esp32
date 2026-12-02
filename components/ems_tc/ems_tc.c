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
#include "ems_tc.h"

#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "ems_max3185x.h"
#include "ems_platform.h"
#include "ems_store.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "tc";

#define CYCLE_MS 1000
#define FIRST_CONVERSION_MS 250

typedef struct {
    spi_device_handle_t h;
    int cs;
    int cfg_idx; /* index in cfg->tc[] for names in logs */
    bool in_fault;
} tc_sensor_ctx_t;

typedef struct {
    const ems_config_t *cfg;
    int bus; /* index in cfg->spi[] */
    spi_host_device_t host;
    char name[8];
    spi_device_handle_t dev[4]; /* one per spiMode in use */
    tc_sensor_ctx_t sctx[EMS_MAX_TC];
    ems_tc_sensor_t sensors[EMS_MAX_TC];
    size_t n;
} tc_bank_ctx_t;

static tc_bank_ctx_t s_bank[EMS_MAX_SPI];

/* Transfer of one sensor: manual CS around a polling transmit (REQ-TC-014, REQ-TC-031). */
static ems_err_t tc_raw_xfer(void *ctx, const uint8_t *tx, uint8_t *rx, size_t len) {
    tc_sensor_ctx_t *s = ctx;
    static const uint8_t zeros[8] = {0};
    if (len > 8) {
        return EMS_ERR_ARG;
    }
    spi_transaction_t t = {
        .length = len * 8,
        .tx_buffer = tx != NULL ? tx : zeros,
        .rx_buffer = rx,
    };
    uint8_t scratch[8];
    if (rx == NULL) {
        t.rx_buffer = scratch; /* full duplex: the driver needs somewhere to put the answer */
    }
    return spi_device_polling_transmit(s->h, &t) == ESP_OK ? EMS_OK : EMS_ERR_BUS;
}

static void tc_cs_set(void *ctx, int level) {
    gpio_set_level(((tc_sensor_ctx_t *)ctx)->cs, level);
}

static ems_err_t tc_xfer(void *ctx, const uint8_t *tx, uint8_t *rx, size_t len) {
    return ems_spi_cs_xfer(tc_cs_set, ctx, tc_raw_xfer, ctx, tx, rx, len);
}

/* REQ-TC-022 / REQ-GEN-020: log the transition into FAULT and the recovery, nothing in between. */
static void tc_event(void *ctx, size_t idx, ems_err_t err, bool reinit, const char *detail) {
    tc_bank_ctx_t *b = ctx;
    tc_sensor_ctx_t *s = &b->sctx[idx];
    const ems_tc_cfg_t *c = &b->cfg->tc[s->cfg_idx];
    if (reinit) {
        ESP_LOGW(TAG, "%s: chip configuration lost, re-initialised", c->id.name);
    }
    if (err != EMS_OK && !s->in_fault) {
        s->in_fault = true;
        ESP_LOGW(TAG, "%s (ch %u): FAULT: %s%s%s", c->id.name, c->id.ch, ems_err_str(err),
                 detail != NULL ? ": " : "", detail != NULL ? detail : "");
    } else if (err == EMS_OK && s->in_fault) {
        s->in_fault = false;
        ESP_LOGI(TAG, "%s (ch %u): recovered", c->id.name, c->id.ch);
    }
}

static void tc_task(void *arg) {
    tc_bank_ctx_t *b = arg;
    int wdt = ems_wdt_register(b->name);
    ems_tc_bank_t bank = {
        .sensors = b->sensors, .n = b->n, .clk = ems_clock(), .event = tc_event, .event_ctx = b};
    ems_tc_bank_init(&bank);
    vTaskDelay(pdMS_TO_TICKS(FIRST_CONVERSION_MS));
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        ems_tc_bank_cycle(&bank, ems_store_publish_cb, NULL);
        ems_wdt_feed(wdt);
        vTaskDelayUntil(&last, pdMS_TO_TICKS(CYCLE_MS));
    }
}

static bool start_bank(const ems_config_t *cfg, int bus, tc_bank_ctx_t *b) {
    const ems_spi_cfg_t *sc = &cfg->spi[bus];
    b->cfg = cfg;
    b->bus = bus;
    b->host = (sc->dev == 2) ? SPI2_HOST : SPI3_HOST;
    (void)snprintf(b->name, sizeof b->name, "%s", sc->dev == 2 ? "tc_a" : "tc_b");

    /* REQ-TC-032: every CS driven high before the bus is initialised */
    for (int i = 0; i < cfg->n_tc; i++) {
        if (cfg->tc[i].bus == bus && cfg->tc[i].id.enabled) {
            gpio_config_t io = {.pin_bit_mask = 1ULL << cfg->tc[i].gpio, .mode = GPIO_MODE_OUTPUT};
            gpio_set_level(cfg->tc[i].gpio, 1);
            gpio_config(&io);
            gpio_set_level(cfg->tc[i].gpio, 1);
        }
    }
    spi_bus_config_t bc = {.sclk_io_num = sc->sclk,
                           .mosi_io_num = sc->mosi,
                           .miso_io_num = sc->miso,
                           .quadwp_io_num = -1,
                           .quadhd_io_num = -1,
                           .max_transfer_sz = 16};
    esp_err_t e = spi_bus_initialize(b->host, &bc, SPI_DMA_DISABLED);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "%s: spi_bus_initialize failed (%d): channels stay FAULT", b->name, (int)e);
        return false;
    }
    for (int i = 0; i < cfg->n_tc; i++) {
        const ems_tc_cfg_t *c = &cfg->tc[i];
        if (c->bus != bus || !c->id.enabled) {
            continue;
        }
        if (b->dev[c->spi_mode] == NULL) {
            spi_device_interface_config_t dc = {.clock_speed_hz = (int)sc->speed_hz,
                                                .mode = c->spi_mode,
                                                .spics_io_num = -1,
                                                .queue_size = 1};
            e = spi_bus_add_device(b->host, &dc, &b->dev[c->spi_mode]);
            if (e != ESP_OK) {
                ESP_LOGE(TAG, "%s: add device mode %u failed (%d)", b->name, c->spi_mode, (int)e);
                return false;
            }
        }
        size_t k = b->n++;
        b->sctx[k] = (tc_sensor_ctx_t){.h = b->dev[c->spi_mode], .cs = c->gpio, .cfg_idx = i};
        b->sensors[k] = (ems_tc_sensor_t){.chip = c->chip,
                                          .tc_type = c->tc_type,
                                          .ch = c->id.ch,
                                          .enabled = true,
                                          .r0 = c->r0,
                                          .r0_offset = c->r0_offset,
                                          .dev = {.xfer = tc_xfer, .ctx = &b->sctx[k]}};
    }
    return true;
}

void ems_tc_start(const ems_config_t *cfg) {
    for (int bus = 0; bus < cfg->n_spi; bus++) {
        bool any = false;
        for (int i = 0; i < cfg->n_tc; i++) {
            any = any || (cfg->tc[i].bus == bus && cfg->tc[i].id.enabled);
        }
        if (!any) {
            continue; /* REQ-GEN-012 */
        }
        tc_bank_ctx_t *b = &s_bank[bus];
        memset(b, 0, sizeof *b);
        if (!start_bank(cfg, bus, b)) {
            continue; /* the other bank is unaffected */
        }
        xTaskCreatePinnedToCore(tc_task, b->name, 4096, b, 6, NULL, 1);
        ESP_LOGI(TAG, "%s: %u sensors on spi%d", b->name, (unsigned)b->n, cfg->spi[bus].dev);
    }
}
