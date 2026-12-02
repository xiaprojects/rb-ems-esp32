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
#include "ems_adc_cycle.h"

#define CHANNEL_GAP_MS 50

void ems_adc_cycle_run(ems_adc_cycle_t *c, ems_publish_fn publish, void *ctx) {
    bool first = true;
    for (size_t i = 0; i < c->n; i++) {
        ems_adc_channel_t *ch = &c->chans[i];
        if (!ch->enabled) {
            continue;
        }
        if (!first) {
            c->bus.clk->delay_ms(c->bus.clk->ctx, CHANNEL_GAP_MS);
        }
        first = false;
        double volts = 0;
        ems_err_t e = ems_ads1115_read(&c->bus, &ch->opts, &volts);
        if (e == EMS_OK) {
            float v = (float)ems_scale(volts, ch->r0, ch->r0_offset);
            v = ems_avg_apply(&ch->avg, ch->average_level, v);
            if (ch->vt == EMS_VT_INT) {
                v = (float)(int)v; /* truncation toward zero, as the Go int conversion */
            }
            publish(ctx, ch->ch, v, EMS_ST_OK);
        } else {
            publish(ctx, ch->ch, 0.0f, EMS_ST_FAULT);
        }
        if (c->event != NULL) {
            c->event(c->event_ctx, i, e);
        }
    }
}

uint32_t ems_adc_cycle_min_period_ms(const ems_adc_cycle_t *c) {
    uint32_t total = 0;
    uint32_t n = 0;
    for (size_t i = 0; i < c->n; i++) {
        uint16_t bits;
        uint32_t conv;
        if (!c->chans[i].enabled ||
            ems_ads1115_rate(c->chans[i].opts.dr_sps, &bits, &conv) != EMS_OK) {
            continue;
        }
        total += conv + 10 + 2; /* conversion wait + the I2C transactions */
        n++;
    }
    return n > 0 ? total + CHANNEL_GAP_MS * (n - 1) : 0;
}
