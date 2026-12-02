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
#ifndef EMS_RPM_H
#define EMS_RPM_H

#include "ems_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Above this the pulse count of one window is treated as noise or a wrong ppr (REQ-RPM-005). */
#define EMS_RPM_SANITY_MAX 20000

typedef struct {
    int ppr;
    uint32_t window_ms;
    double alpha; /* clamped to [0, 1] on use */
    bool init;
    double ema;
} ems_rpm_t;

/* Pulses in one window from two readings of a free-running (accumulated) counter. Wrap safe. */
uint32_t ems_rpm_pulse_delta(int32_t now, int32_t prev);

/* Largest pulse count one window can carry below EMS_RPM_SANITY_MAX. */
uint32_t ems_rpm_max_pulses(const ems_rpm_t *r);

/* One window: raw = pulses / window_s * 60 / ppr (nominal window, as rb-ems-go), EMA smoothing
 * (the first sample initialises it). Returns the smoothed RPM rounded to int. */
int ems_rpm_update(ems_rpm_t *r, uint32_t pulses, double *raw_rpm);

typedef struct {
    int min_delta;
    uint32_t max_gap_ms;
    int last_sent;
    uint32_t last_sent_ms;
    bool any;
} ems_rpm_send_t;

/* WiFi send rule: the first value, then |rpm - last_sent| >= min_delta or max_gap_ms elapsed. */
bool ems_rpm_should_send(const ems_rpm_send_t *s, int rpm, uint32_t now_ms);

/* Call only after a successful send. */
void ems_rpm_mark_sent(ems_rpm_send_t *s, int rpm, uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif
