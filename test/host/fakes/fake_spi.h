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
#ifndef FAKE_SPI_H
#define FAKE_SPI_H

#include <string.h>

#include "ems_max3185x.h"

/* Fake SPI device: a MAX31856 register map or a fixed MAX31855 frame. Records every transaction. */
typedef struct {
    uint8_t tx[8];
    size_t len;
} fake_txn_t;

typedef struct {
    fake_txn_t log[64];
    int n;
    uint8_t regs[16];
    uint32_t frame31855;
    bool is31856;
    bool fail; /* every transfer fails with EMS_ERR_BUS */
} fake_spi_t;

static inline ems_err_t fake_spi_xfer(void *ctx, const uint8_t *tx, uint8_t *rx, size_t len) {
    fake_spi_t *f = ctx;
    if (f->n < 64) {
        memset(&f->log[f->n], 0, sizeof f->log[f->n]);
        if (tx != NULL) {
            memcpy(f->log[f->n].tx, tx, len > 8 ? 8 : len);
        }
        f->log[f->n].len = len;
        f->n++;
    }
    if (f->fail) {
        return EMS_ERR_BUS;
    }
    if (!f->is31856) {
        for (size_t i = 0; i < len && rx != NULL; i++) {
            rx[i] = (uint8_t)(f->frame31855 >> (24 - 8 * (unsigned)i));
        }
        return EMS_OK;
    }
    uint8_t addr = tx[0] & 0x7Fu;
    if ((tx[0] & 0x80u) != 0) {
        for (size_t i = 1; i < len; i++) {
            f->regs[(addr + i - 1) & 0x0F] = tx[i];
        }
    } else if (rx != NULL) {
        for (size_t i = 1; i < len; i++) {
            rx[i] = f->regs[(addr + i - 1) & 0x0F];
        }
    }
    return EMS_OK;
}

static inline ems_spi_dev_t fake_spi_dev(fake_spi_t *f) {
    ems_spi_dev_t d = {.xfer = fake_spi_xfer, .ctx = f};
    return d;
}

/* Puts the LTC registers 0x0C..0x0E of a fake MAX31856 */
static inline void fake_set_ltc(fake_spi_t *f, uint32_t raw24) {
    f->regs[0x0C] = (uint8_t)(raw24 >> 16);
    f->regs[0x0D] = (uint8_t)(raw24 >> 8);
    f->regs[0x0E] = (uint8_t)raw24;
}

/* Frame of a MAX31855: tc14 and int12 as in the datasheet table */
static inline uint32_t frame31855(uint32_t tc14, uint32_t int12) {
    return ((tc14 & 0x3FFFu) << 18) | ((int12 & 0xFFFu) << 4);
}

/* A fake clock accumulating the requested delays */
typedef struct {
    uint32_t now;
    uint32_t total_delay;
} fake_clock_t;

static inline void fake_delay(void *ctx, uint32_t ms) {
    fake_clock_t *c = ctx;
    c->now += ms;
    c->total_delay += ms;
}
static inline uint32_t fake_now(void *ctx) {
    return ((fake_clock_t *)ctx)->now;
}
static inline ems_clock_t fake_clock(fake_clock_t *c) {
    ems_clock_t k = {.delay_ms = fake_delay, .now_ms = fake_now, .ctx = c};
    return k;
}

#endif
