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
#include "ems_ads1115.h"

#define REG_CONV 0x00
#define REG_CONFIG 0x01
#define OS_BIT 0x8000u

ems_err_t ems_ads1115_gain(int gain_mv, uint16_t *bits, double *lsb_volts) {
    static const struct {
        int mv;
        uint16_t bits;
        double lsb;
    } t[] = {{6144, 0x0000, 187.5e-6}, {4096, 0x0200, 125e-6},   {2048, 0x0400, 62.5e-6},
             {1024, 0x0600, 31.25e-6}, {512, 0x0800, 15.625e-6}, {256, 0x0A00, 7.8125e-6}};
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) {
        if (t[i].mv == gain_mv) {
            *bits = t[i].bits;
            *lsb_volts = t[i].lsb;
            return EMS_OK;
        }
    }
    return EMS_ERR_ARG;
}

ems_err_t ems_ads1115_rate(int dr_sps, uint16_t *bits, uint32_t *conv_ms) {
    static const struct {
        int sps;
        uint16_t bits;
        uint32_t conv;
    } t[] = {{8, 0x0000, 125}, {16, 0x0020, 63}, {32, 0x0040, 32}, {64, 0x0060, 16},
             {128, 0x0080, 8}, {250, 0x00A0, 4}, {475, 0x00C0, 3}, {860, 0x00E0, 2}};
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) {
        if (t[i].sps == dr_sps) {
            *bits = t[i].bits;
            *conv_ms = t[i].conv;
            return EMS_OK;
        }
    }
    return EMS_ERR_ARG;
}

ems_err_t ems_ads1115_mux(int channel, int channel_neg, uint16_t *bits) {
    if (channel_neg < 0) {
        if (channel < 0 || channel > 3) {
            return EMS_ERR_ARG;
        }
        *bits = (uint16_t)(0x4000 + (channel << 12));
        return EMS_OK;
    }
    if (channel == 0 && channel_neg == 1) {
        *bits = 0x0000;
    } else if (channel == 0 && channel_neg == 3) {
        *bits = 0x1000;
    } else if (channel == 1 && channel_neg == 3) {
        *bits = 0x2000;
    } else if (channel == 2 && channel_neg == 3) {
        *bits = 0x3000;
    } else {
        return EMS_ERR_ARG;
    }
    return EMS_OK;
}

ems_err_t ems_ads1115_read(const ems_i2c_bus_t *b, const ems_ads1115_opts_t *o, double *volts) {
    uint16_t gain_bits, rate_bits, mux_bits;
    double lsb;
    uint32_t conv;
    if (ems_ads1115_gain(o->gain_mv, &gain_bits, &lsb) != EMS_OK ||
        ems_ads1115_rate(o->dr_sps, &rate_bits, &conv) != EMS_OK ||
        ems_ads1115_mux(o->channel, o->channel_neg, &mux_bits) != EMS_OK) {
        return EMS_ERR_ARG;
    }
    uint16_t cfg = (uint16_t)(OS_BIT | mux_bits | gain_bits | 0x0100u | rate_bits | 0x0003u);
    uint8_t w[3] = {REG_CONFIG, (uint8_t)(cfg >> 8), (uint8_t)(cfg & 0xFFu)};
    if (b->xfer(b->ctx, o->addr, w, 3, NULL, 0) != EMS_OK) {
        return EMS_ERR_BUS;
    }
    b->clk->delay_ms(b->clk->ctx, conv + 10);
    uint32_t deadline = b->clk->now_ms(b->clk->ctx) + 2 * conv + 50;
    for (;;) {
        uint8_t reg = REG_CONFIG;
        uint8_t r[2] = {0, 0};
        if (b->xfer(b->ctx, o->addr, &reg, 1, r, 2) != EMS_OK) {
            return EMS_ERR_BUS;
        }
        uint16_t u = (uint16_t)(((uint16_t)r[0] << 8) | r[1]);
        if ((u & OS_BIT) != 0) {
            break;
        }
        if ((int32_t)(b->clk->now_ms(b->clk->ctx) - deadline) > 0) {
            return EMS_ERR_TIMEOUT;
        }
        b->clk->delay_ms(b->clk->ctx, 10);
    }
    uint8_t reg = REG_CONV;
    uint8_t r[2] = {0, 0};
    if (b->xfer(b->ctx, o->addr, &reg, 1, r, 2) != EMS_OK) {
        return EMS_ERR_BUS;
    }
    int16_t raw = (int16_t)(((uint16_t)r[0] << 8) | r[1]);
    double v = (double)raw * lsb;
    if (o->clamp0 && v < 0) {
        v = 0;
    }
    *volts = v;
    return EMS_OK;
}
