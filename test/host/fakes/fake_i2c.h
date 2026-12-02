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
#ifndef FAKE_I2C_H
#define FAKE_I2C_H

#include <string.h>

#include "ems_ads1115.h"
#include "fake_spi.h" /* fake_clock_t */

/* Fake I2C bus with up to 4 ADS1115 chips (0x48..0x4B). A missing chip NACKs (EMS_ERR_BUS). */
typedef struct {
    bool present;
    uint16_t cfg;  /* last config word written */
    int16_t conv;  /* conversion result */
    bool os_never; /* the OS bit never sets */
    int cfg_writes;
    uint8_t ptr;
} fake_ads_t;

typedef struct {
    fake_ads_t chip[4];
    int total_xfers;
    int writes;
    bool fail;
} fake_i2c_t;

static inline ems_err_t fake_i2c_xfer(void *ctx, uint8_t addr, const uint8_t *w, size_t wlen,
                                      uint8_t *r, size_t rlen) {
    fake_i2c_t *f = ctx;
    f->total_xfers++;
    if (f->fail || addr < 0x48 || addr > 0x4B || !f->chip[addr - 0x48].present) {
        return EMS_ERR_BUS;
    }
    fake_ads_t *c = &f->chip[addr - 0x48];
    if (wlen >= 1) {
        c->ptr = w[0];
        f->writes++;
    }
    if (wlen == 3) {
        c->cfg = (uint16_t)((w[1] << 8) | w[2]);
        c->cfg_writes++;
    }
    if (rlen == 2) {
        uint16_t v = (c->ptr == 1) ? (uint16_t)((c->cfg & 0x7FFFu) | (c->os_never ? 0u : 0x8000u))
                                   : (uint16_t)c->conv;
        r[0] = (uint8_t)(v >> 8);
        r[1] = (uint8_t)v;
    }
    return EMS_OK;
}

#endif
