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
#include "ems_max3185x.h"

#include "ems_scale.h"

#define REG_CR0 0x00
#define REG_CR1 0x01
#define REG_LTCBH 0x0C
#define CR0_AUTOCONV 0x80

ems_err_t ems_spi_cs_xfer(ems_cs_set_fn cs, void *cs_ctx, ems_spi_xfer_fn xfer, void *xfer_ctx,
                          const uint8_t *tx, uint8_t *rx, size_t len) {
    cs(cs_ctx, 1);
    cs(cs_ctx, 0);
    ems_err_t e = xfer(xfer_ctx, tx, rx, len);
    cs(cs_ctx, 1);
    return e;
}

ems_err_t ems_max31855_read_full(const ems_spi_dev_t *d, max31855_result_t *r) {
    uint8_t rx[4] = {0};
    ems_err_t e = d->xfer(d->ctx, NULL, rx, sizeof rx);
    if (e != EMS_OK) {
        return EMS_ERR_BUS;
    }
    uint32_t raw = ((uint32_t)rx[0] << 24) | ((uint32_t)rx[1] << 16) | ((uint32_t)rx[2] << 8) |
                   (uint32_t)rx[3];
    if (raw == 0u || raw == 0xFFFFFFFFu) {
        return EMS_ERR_NO_RESPONSE;
    }
    max31855_result_t res = ems_decode_max31855(raw);
    if (r != NULL) {
        *r = res;
    }
    return res.fault ? EMS_ERR_FAULT : EMS_OK;
}

ems_err_t ems_max31855_read(const ems_spi_dev_t *d, double *temp_c) {
    max31855_result_t r;
    ems_err_t e = ems_max31855_read_full(d, &r);
    if (e == EMS_OK) {
        *temp_c = r.tc_c;
    }
    return e;
}

/* write = [reg | 0x80, data], read = [reg & 0x7F, 0 x n] with the data in rx[1..n] */
static ems_err_t reg_write(const ems_spi_dev_t *d, uint8_t reg, uint8_t val) {
    uint8_t tx[2] = {(uint8_t)(reg | 0x80u), val};
    return d->xfer(d->ctx, tx, NULL, sizeof tx);
}

static ems_err_t reg_read(const ems_spi_dev_t *d, uint8_t reg, uint8_t *out, size_t n) {
    uint8_t tx[4] = {(uint8_t)(reg & 0x7Fu), 0, 0, 0};
    uint8_t rx[4] = {0};
    if (n == 0 || n > 3) {
        return EMS_ERR_ARG;
    }
    ems_err_t e = d->xfer(d->ctx, tx, rx, n + 1);
    if (e != EMS_OK) {
        return EMS_ERR_BUS;
    }
    for (size_t i = 0; i < n; i++) {
        out[i] = rx[i + 1];
    }
    return EMS_OK;
}

ems_err_t ems_max31856_init(const ems_spi_dev_t *d, uint8_t tc_type) {
    uint8_t cr1 = 0;
    if (reg_write(d, REG_CR0, CR0_AUTOCONV) != EMS_OK) {
        return EMS_ERR_BUS;
    }
    if (reg_read(d, REG_CR1, &cr1, 1) != EMS_OK) {
        return EMS_ERR_BUS;
    }
    if (reg_write(d, REG_CR1, (uint8_t)((cr1 & 0xF0u) | (tc_type & 0x0Fu))) != EMS_OK) {
        return EMS_ERR_BUS;
    }
    return EMS_OK;
}

ems_err_t ems_max31856_read(const ems_spi_dev_t *d, uint8_t tc_type, double *temp_c, bool *reinit) {
    uint8_t cr[2] = {0, 0};
    if (reinit != NULL) {
        *reinit = false;
    }
    ems_err_t e = reg_read(d, REG_CR0, cr, 2);
    if (e != EMS_OK) {
        return e;
    }
    if (cr[0] != CR0_AUTOCONV || (cr[1] & 0x0Fu) != (tc_type & 0x0Fu)) {
        if (reinit != NULL) {
            *reinit = true;
        }
        e = ems_max31856_init(d, tc_type);
        return e != EMS_OK ? e : EMS_ERR_FAULT; /* no valid conversion yet */
    }
    uint8_t b[3] = {0, 0, 0};
    e = reg_read(d, REG_LTCBH, b, 3);
    if (e != EMS_OK) {
        return e;
    }
    uint32_t raw = ((uint32_t)b[0] << 16) | ((uint32_t)b[1] << 8) | (uint32_t)b[2];
    if (raw == 0u || raw == 0x7FFFFFu) {
        return EMS_ERR_NO_RESPONSE;
    }
    *temp_c = ems_decode_max31856_ltc(b);
    return EMS_OK;
}

void ems_tc_bank_init(const ems_tc_bank_t *bank) {
    for (size_t i = 0; i < bank->n; i++) {
        const ems_tc_sensor_t *s = &bank->sensors[i];
        if (!s->enabled || s->chip != EMS_TC_MAX31856) {
            continue;
        }
        ems_err_t e = ems_max31856_init(&s->dev, s->tc_type);
        if (e != EMS_OK && bank->event != NULL) {
            bank->event(bank->event_ctx, i, e, false, NULL);
        }
    }
}

void ems_tc_bank_cycle(const ems_tc_bank_t *bank, ems_publish_fn publish, void *ctx) {
    bool first = true;
    for (size_t i = 0; i < bank->n; i++) {
        const ems_tc_sensor_t *s = &bank->sensors[i];
        if (!s->enabled) {
            continue;
        }
        if (!first) {
            bank->clk->delay_ms(bank->clk->ctx, 20);
        }
        first = false;
        double t = 0;
        bool reinit = false;
        char text[48] = "";
        ems_err_t e;
        if (s->chip == EMS_TC_MAX31855) {
            max31855_result_t r;
            e = ems_max31855_read_full(&s->dev, &r);
            if (e == EMS_OK) {
                t = r.tc_c;
            } else if (e == EMS_ERR_FAULT) {
                ems_max31855_status_text(&r, text, sizeof text);
            }
        } else {
            e = ems_max31856_read(&s->dev, s->tc_type, &t, &reinit);
        }
        if (e == EMS_OK) {
            publish(ctx, s->ch, (float)ems_scale(t, s->r0, s->r0_offset), EMS_ST_OK);
        } else {
            publish(ctx, s->ch, 0.0f, EMS_ST_FAULT);
        }
        if (bank->event != NULL) {
            bank->event(bank->event_ctx, i, e, reinit, text[0] != '\0' ? text : NULL);
        }
    }
}
