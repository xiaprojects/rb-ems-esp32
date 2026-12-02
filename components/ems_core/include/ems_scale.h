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
#ifndef EMS_SCALE_H
#define EMS_SCALE_H

#include "ems_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Linear scaling of rb-ems-go: raw * r0 + r0Offset. */
double ems_scale(double raw, double r0, double r0_offset);

/* ADC average_level filter state (rb-ems-go adc.go): one per channel, kept across cycles. */
typedef struct {
    bool init;
    float state;
} ems_avg_t;

/* level <= 0: passthrough. Otherwise, when a state exists, v = (state * level + v) / (level + 1);
 * the state becomes v. Call only after a successful read. */
float ems_avg_apply(ems_avg_t *f, int level, float v);

#ifdef __cplusplus
}
#endif

#endif
