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
#include "ems_wifi_sched.h"

#include "ems_config.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

void ems_wifi_sched_init(ems_wifi_sched_t *s, ems_http_post_fn post, void *ctx, int rpm_ch,
                         int rpm_min_delta, uint32_t rpm_max_gap_ms) {
    memset(s, 0, sizeof *s);
    s->post = post;
    s->ctx = ctx;
    s->rpm_ch = rpm_ch;
    s->rpm_send.min_delta = rpm_min_delta;
    s->rpm_send.max_gap_ms = rpm_max_gap_ms;
}

static bool do_post(ems_wifi_sched_t *s, const char *body, uint32_t now_ms) {
    int status = 0;
    if (s->post(s->ctx, body, &status) == EMS_OK && status == 200) {
        s->ok_seen = true;
        s->last_ok_ms = now_ms;
        return true;
    }
    return false;
}

void ems_wifi_sched_tick(ems_wifi_sched_t *s, uint32_t now_ms, const ems_proto_item_t *items,
                         size_t count) {
    ems_proto_item_t rest[EMS_MAX_CH];
    size_t nr = 0;
    const ems_proto_item_t *rpm = NULL;
    for (size_t i = 0; i < count && nr < EMS_MAX_CH; i++) {
        if ((int)items[i].ch == s->rpm_ch) {
            rpm = &items[i];
        } else {
            rest[nr++] = items[i];
        }
    }
    if (!s->data_sent || (uint32_t)(now_ms - s->last_data_ms) >= 1000u) {
        char body[1100];
        int n = ems_proto_http_payload(body, sizeof body, rest, nr);
        if (n > 2) { /* more than "{}" */
            (void)do_post(s, body, now_ms);
        }
        s->data_sent = true;
        s->last_data_ms = now_ms;
    }
    if (rpm != NULL && rpm->st == EMS_ST_OK && isfinite(rpm->value)) {
        int v = (int)lroundf(rpm->value);
        if (ems_rpm_should_send(&s->rpm_send, v, now_ms)) {
            char body[64];
            (void)snprintf(body, sizeof body, "{\"%s\":%d}", rpm->name, v);
            if (do_post(s, body, now_ms)) {
                ems_rpm_mark_sent(&s->rpm_send, v, now_ms);
            }
        }
    }
}

bool ems_wifi_sched_healthy(const ems_wifi_sched_t *s, uint32_t now_ms) {
    return s->ok_seen && (uint32_t)(now_ms - s->last_ok_ms) <= 3000u;
}
