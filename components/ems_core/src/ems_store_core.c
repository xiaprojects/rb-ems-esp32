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
#include "ems_store_core.h"

#include <stdio.h>
#include <string.h>

static void mark(ems_store_core_t *s, const ems_ident_t *id, ems_value_type_t vt, uint32_t stale) {
    if (!id->enabled) {
        return;
    }
    ems_store_entry_t *e = &s->e[id->ch];
    e->configured = true;
    e->vt = vt;
    e->stale_ms = stale;
    (void)snprintf(e->name, sizeof e->name, "%s", id->name);
    (void)snprintf(e->title, sizeof e->title, "%s", id->title);
}

void ems_store_core_init(ems_store_core_t *s, const ems_config_t *cfg) {
    memset(s, 0, sizeof *s);
    for (int i = 0; i < cfg->n_tc; i++) {
        mark(s, &cfg->tc[i].id, EMS_VT_FLOAT, EMS_STALE_DEFAULT_MS);
    }
    for (int i = 0; i < cfg->n_adc; i++) {
        mark(s, &cfg->adc[i].id, cfg->adc[i].vt, EMS_STALE_DEFAULT_MS);
    }
    if (cfg->rpm.present) {
        mark(s, &cfg->rpm.id, EMS_VT_INT, 3u * cfg->rpm.window_ms); /* REQ-STO-004 */
    }
    for (int i = 0; i < cfg->n_disc; i++) {
        mark(s, &cfg->disc[i].id, EMS_VT_INT, EMS_STALE_DEFAULT_MS);
    }
}

void ems_store_core_set_stale(ems_store_core_t *s, uint8_t ch, uint32_t stale_ms) {
    if (ch < EMS_MAX_CH && s->e[ch].configured) {
        s->e[ch].stale_ms = stale_ms;
    }
}

void ems_store_core_publish(ems_store_core_t *s, uint8_t ch, float value, ems_status_t st,
                            uint32_t now_ms) {
    if (ch >= EMS_MAX_CH || !s->e[ch].configured) {
        return;
    }
    ems_store_entry_t *e = &s->e[ch];
    e->value = value;
    e->status = st;
    e->seq++;
    e->updated_ms = now_ms;
    e->published = true;
    e->dirty = EMS_CONS_USB | EMS_CONS_WIFI | EMS_CONS_BLE;
}

void ems_store_core_touch(ems_store_core_t *s, uint8_t ch, uint32_t now_ms) {
    if (ch < EMS_MAX_CH && s->e[ch].configured && s->e[ch].published) {
        s->e[ch].updated_ms = now_ms;
    }
}

static void fill(const ems_store_entry_t *e, uint8_t ch, uint32_t now_ms, ems_proto_item_t *it) {
    bool stale = !e->published || (uint32_t)(now_ms - e->updated_ms) > e->stale_ms;
    it->name = e->name;
    it->ch = ch;
    it->vt = e->vt;
    it->seq = e->seq;
    it->st = (stale || e->status != EMS_ST_OK) ? EMS_ST_FAULT : EMS_ST_OK;
    it->value = (it->st == EMS_ST_OK) ? e->value : 0.0f;
}

size_t ems_store_core_take_dirty(ems_store_core_t *s, uint32_t consumer, uint32_t now_ms,
                                 ems_proto_item_t *out, size_t max) {
    size_t n = 0;
    for (uint8_t ch = 0; ch < EMS_MAX_CH && n < max; ch++) {
        ems_store_entry_t *e = &s->e[ch];
        if (e->configured && (e->dirty & consumer) != 0) {
            fill(e, ch, now_ms, &out[n++]);
            e->dirty &= ~consumer;
        }
    }
    return n;
}

size_t ems_store_core_snapshot(ems_store_core_t *s, uint32_t clear_consumer, uint32_t now_ms,
                               ems_proto_item_t *out, size_t max) {
    size_t n = 0;
    for (uint8_t ch = 0; ch < EMS_MAX_CH && n < max; ch++) {
        ems_store_entry_t *e = &s->e[ch];
        if (e->configured) {
            fill(e, ch, now_ms, &out[n++]);
            e->dirty &= ~clear_consumer;
        }
    }
    return n;
}
