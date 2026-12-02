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
#ifndef EMS_ADC_CYCLE_H
#define EMS_ADC_CYCLE_H

#include "ems_ads1115.h"
#include "ems_scale.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool enabled;
    uint8_t ch;
    ems_ads1115_opts_t opts;
    double r0, r0_offset;
    ems_value_type_t vt;
    int average_level;
    ems_avg_t avg; /* state kept across cycles */
} ems_adc_channel_t;

/* Reports every channel read (err = EMS_OK or the failure). */
typedef void (*ems_adc_event_fn)(void *ctx, size_t idx, ems_err_t err);

typedef struct {
    ems_adc_channel_t *chans;
    size_t n;
    ems_i2c_bus_t bus;
    ems_adc_event_fn event; /* optional */
    void *event_ctx;
} ems_adc_cycle_t;

/* One cycle: channels in order, 50 ms between channels. Each enabled channel publishes OK
 * (scaled, optionally averaged, optionally truncated to int) or FAULT. A failing channel or chip
 * never stops the others. */
void ems_adc_cycle_run(ems_adc_cycle_t *c, ems_publish_fn publish, void *ctx);

/* Minimum time one cycle needs (all enabled channels), in ms, from the datasheet conversion
 * times. When above 1000 the task period stretches to this value. */
uint32_t ems_adc_cycle_min_period_ms(const ems_adc_cycle_t *c);

#ifdef __cplusplus
}
#endif

#endif
