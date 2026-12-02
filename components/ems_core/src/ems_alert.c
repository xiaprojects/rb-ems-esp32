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
#include "ems_alert.h"

#include <stdio.h>
#include <string.h>

#include "ems_proto.h"

void ems_alert_init(ems_alert_tracker_t *t, int threshold, ems_alert_post_fn post, void *ctx) {
    memset(t, 0, sizeof *t);
    t->post = post;
    t->ctx = ctx;
    t->threshold = threshold;
}

static bool idx_ok(int i) {
    return i >= 0 && i < EMS_MAX_CH;
}

void ems_alert_failure(ems_alert_tracker_t *t, int probe_idx, const char *name, const char *title) {
    if (t->threshold <= 0 || !idx_ok(probe_idx)) {
        return;
    }
    ems_alert_probe_t *p = &t->probe[probe_idx];
    p->seen = true;
    if (p->failures < t->threshold) {
        p->failures++;
    }
    if (p->open || p->failures < t->threshold) {
        return;
    }
    char full[96];
    (void)snprintf(full, sizeof full, "%s probe failure",
                   (title != NULL && title[0] != '\0') ? title : name);
    char body[192];
    if (ems_proto_alert_raise(body, sizeof body, full) < 0) {
        return;
    }
    int status = 0, id = 0;
    bool has_id = false;
    if (t->post(t->ctx, body, &status, &id, &has_id) != EMS_OK || status != 200 || !has_id) {
        return; /* not raised: the next failure retries */
    }
    p->open = true;
    p->id = id;
}

static void end_one(ems_alert_tracker_t *t, ems_alert_probe_t *p) {
    char body[64];
    if (ems_proto_alert_end(body, sizeof body, p->id) < 0) {
        return;
    }
    int status = 0, id = 0;
    bool has_id = false;
    if (t->post(t->ctx, body, &status, &id, &has_id) != EMS_OK ||
        (status != 200 && status != 404)) {
        return; /* stays open: the next success retries */
    }
    p->open = false;
    p->id = 0;
}

void ems_alert_success(ems_alert_tracker_t *t, int probe_idx, const char *name) {
    (void)name;
    if (t->threshold <= 0 || !idx_ok(probe_idx)) {
        return;
    }
    ems_alert_probe_t *p = &t->probe[probe_idx];
    if (!p->seen) {
        return;
    }
    p->failures = 0;
    if (p->open) {
        end_one(t, p);
    }
}

void ems_alert_end_all(ems_alert_tracker_t *t) {
    if (t->threshold <= 0) {
        return;
    }
    for (int i = 0; i < EMS_MAX_CH; i++) {
        if (t->probe[i].open) {
            end_one(t, &t->probe[i]);
        }
        t->probe[i].failures = 0;
    }
}

ems_err_t ems_alert_derive_url(const char *alert_url, const char *data_url, char *out, size_t n) {
    if (n == 0) {
        return EMS_ERR_ARG;
    }
    out[0] = '\0';
    if (alert_url != NULL && alert_url[0] != '\0') {
        if (strlen(alert_url) >= n) {
            return EMS_ERR_OVERFLOW;
        }
        (void)snprintf(out, n, "%s", alert_url);
        return EMS_OK;
    }
    if (data_url == NULL) {
        return EMS_OK;
    }
    const char *sep = strstr(data_url, "://");
    if (sep == NULL || sep == data_url) {
        return EMS_OK;
    }
    const char *host = sep + 3;
    size_t hl = strcspn(host, "/?#");
    if (hl == 0) {
        return EMS_OK;
    }
    int w = snprintf(out, n, "%.*s%.*s/alert", (int)(sep + 3 - data_url), data_url, (int)hl, host);
    if (w < 0 || (size_t)w >= n) {
        out[0] = '\0';
        return EMS_ERR_OVERFLOW;
    }
    return EMS_OK;
}

bool ems_alert_setup(ems_alert_tracker_t *t, const char *alert_url, const char *data_url,
                     int threshold, ems_alert_post_fn post, void *ctx, char *url_out,
                     size_t url_n) {
    ems_alert_init(t, threshold, post, ctx);
    if (ems_alert_derive_url(alert_url, data_url, url_out, url_n) != EMS_OK || url_out[0] == '\0') {
        t->threshold = 0;
    }
    return t->threshold > 0;
}
