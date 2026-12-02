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
#ifndef EMS_ALERT_H
#define EMS_ALERT_H

#include "ems_config.h"
#include "ems_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* RB-01 EVENT_TYPE_EMS_GENERIC_FAILURE */
#define EMS_ALERT_TYPE_FAILURE 13

/* post: send the JSON body to the alert URL. Fills *http_status, and *id when the answer carries
 * {"Id":n} (*has_id). Returns EMS_OK on transport success (any status), EMS_ERR_BUS on a
 * transport failure. */
typedef ems_err_t (*ems_alert_post_fn)(void *ctx, const char *json, int *http_status, int *id,
                                       bool *has_id);

typedef struct {
    int failures;
    int id;
    bool open;
    bool seen;
} ems_alert_probe_t;

/* Port of rb-ems-go alert.go. Probes are indexed by channel number (0..EMS_MAX_CH-1). */
typedef struct {
    ems_alert_post_fn post;
    void *ctx;
    int threshold; /* <= 0: disabled, no HTTP at all */
    ems_alert_probe_t probe[EMS_MAX_CH];
} ems_alert_tracker_t;

void ems_alert_init(ems_alert_tracker_t *t, int threshold, ems_alert_post_fn post, void *ctx);

/* One failed read of the probe. Raises the alert at `threshold` failures in a row; if RB-01 could
 * not take it, the next failure retries. */
void ems_alert_failure(ems_alert_tracker_t *t, int probe_idx, const char *name, const char *title);

/* One good read. Ends the open alert if any; if RB-01 could not take it, the next success retries.
 * HTTP 404 counts as ended. */
void ems_alert_success(ems_alert_tracker_t *t, int probe_idx, const char *name);

/* Best effort, one attempt each: ends every open alert (WiFi is no longer the active link). */
void ems_alert_end_all(ems_alert_tracker_t *t);

/* alert_url if not empty, else scheme://host[:port]/alert derived from data_url. out = "" when
 * neither works. */
ems_err_t ems_alert_derive_url(const char *alert_url, const char *data_url, char *out, size_t n);

/* Derives the URL into out and initialises the tracker. Disabled (threshold 0) when the threshold
 * is <= 0 or no URL can be derived. Returns true when enabled. */
bool ems_alert_setup(ems_alert_tracker_t *t, const char *alert_url, const char *data_url,
                     int threshold, ems_alert_post_fn post, void *ctx, char *url_out, size_t url_n);

#ifdef __cplusplus
}
#endif

#endif
