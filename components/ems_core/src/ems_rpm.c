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
#include "ems_rpm.h"

uint32_t ems_rpm_pulse_delta(int32_t now, int32_t prev) {
    return (uint32_t)now - (uint32_t)prev;
}

uint32_t ems_rpm_max_pulses(const ems_rpm_t *r) {
    double window_s = (double)r->window_ms / 1000.0;
    return (uint32_t)((double)EMS_RPM_SANITY_MAX * (double)r->ppr * window_s / 60.0);
}

int ems_rpm_update(ems_rpm_t *r, uint32_t pulses, double *raw_rpm) {
    double window_s = (double)r->window_ms / 1000.0;
    double raw = (double)pulses / window_s * 60.0 / (double)r->ppr;
    double a = r->alpha;
    if (a < 0.0) {
        a = 0.0;
    } else if (a > 1.0) {
        a = 1.0;
    }
    if (!r->init) {
        r->ema = raw;
        r->init = true;
    } else {
        r->ema = a * raw + (1.0 - a) * r->ema;
    }
    if (raw_rpm != NULL) {
        *raw_rpm = raw;
    }
    return (int)(r->ema + 0.5);
}

bool ems_rpm_should_send(const ems_rpm_send_t *s, int rpm, uint32_t now_ms) {
    if (!s->any) {
        return true;
    }
    int d = rpm - s->last_sent;
    if (d < 0) {
        d = -d;
    }
    return d >= s->min_delta || (uint32_t)(now_ms - s->last_sent_ms) >= s->max_gap_ms;
}

void ems_rpm_mark_sent(ems_rpm_send_t *s, int rpm, uint32_t now_ms) {
    s->any = true;
    s->last_sent = rpm;
    s->last_sent_ms = now_ms;
}
