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
#ifndef EMS_WIFI_SCHED_H
#define EMS_WIFI_SCHED_H

#include "ems_proto.h"
#include "ems_rpm.h"
#include "ems_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* POST body to the data URL. Fills *status. Returns EMS_OK on transport success (any status). */
typedef ems_err_t (*ems_http_post_fn)(void *ctx, const char *body, int *status);

typedef struct {
    ems_http_post_fn post;
    void *ctx;
    int rpm_ch; /* -1: no RPM channel */
    ems_rpm_send_t rpm_send;
    bool data_sent;
    uint32_t last_data_ms;
    bool ok_seen;
    uint32_t last_ok_ms;
} ems_wifi_sched_t;

void ems_wifi_sched_init(ems_wifi_sched_t *s, ems_http_post_fn post, void *ctx, int rpm_ch,
                         int rpm_min_delta, uint32_t rpm_max_gap_ms);

/* One 250 ms tick while WiFi is the active link. items = all configured channels. Every 1000 ms
 * POSTs the OK channels except RPM. RPM goes in its own POST whenever ems_rpm_should_send says so,
 * and is marked sent only on HTTP 200. */
void ems_wifi_sched_tick(ems_wifi_sched_t *s, uint32_t now_ms, const ems_proto_item_t *items,
                         size_t count);

/* WiFi POST health: the last POST returned 200 within 3000 ms. */
bool ems_wifi_sched_healthy(const ems_wifi_sched_t *s, uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif
