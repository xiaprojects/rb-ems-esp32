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
#include "ems_proto.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "ems_config.h"
#include "ems_crc.h"

/* ---- small bounded writer ---- */

typedef struct {
    char *b;
    size_t n;
    size_t len;
    bool over;
} wr_t;

static void wr(wr_t *w, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void wr(wr_t *w, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    if (!w->over) {
        int r = vsnprintf(w->b != NULL ? w->b + w->len : NULL, w->b != NULL ? w->n - w->len : 0,
                          fmt, ap);
        if (r < 0 || (w->b != NULL && (size_t)r >= w->n - w->len)) {
            w->over = true;
        } else {
            w->len += (size_t)r;
        }
    }
    va_end(ap);
}

static void wr_escaped(wr_t *w, const char *s) {
    for (; *s != '\0'; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            wr(w, "\\%c", c);
        } else if (c < 0x20) {
            wr(w, "\\u%04x", c);
        } else {
            wr(w, "%c", c);
        }
    }
}

static int finish_line(wr_t *w) {
    if (w->over) {
        return -1;
    }
    uint16_t crc = ems_crc16_ccitt_false((const uint8_t *)w->b, w->len);
    wr(w, "*%04X\n", (unsigned)crc);
    return w->over ? -1 : (int)w->len;
}

/* ---- items ---- */

static bool is_d(const ems_proto_item_t *it) {
    return it->st == EMS_ST_OK && isfinite(it->value);
}

static bool is_f(const ems_proto_item_t *it) {
    return it->st == EMS_ST_FAULT || (it->st == EMS_ST_OK && !isfinite(it->value));
}

static void wr_value(wr_t *w, const ems_proto_item_t *it) {
    if (it->vt == EMS_VT_INT) {
        wr(w, "%ld", lroundf(it->value));
    } else {
        wr(w, "%.3f", (double)it->value);
    }
}

int ems_proto_data_line(char *buf, size_t n, char kind, uint16_t seq, uint32_t t_ms,
                        const ems_proto_item_t *items, size_t count) {
    uint8_t idx[EMS_MAX_CH];
    if (count > EMS_MAX_CH) {
        return -1;
    }
    for (size_t i = 0; i < count; i++) {
        size_t j = i;
        while (j > 0 && items[idx[j - 1]].ch > items[i].ch) {
            idx[j] = idx[j - 1];
            j--;
        }
        idx[j] = (uint8_t)i;
    }
    wr_t w = {.b = buf, .n = n};
    wr(&w, "{\"k\":\"%c\",\"v\":1,\"seq\":%u,\"t\":%lu,\"d\":{", kind, (unsigned)seq,
       (unsigned long)t_ms);
    bool first = true;
    for (size_t i = 0; i < count; i++) {
        const ems_proto_item_t *it = &items[idx[i]];
        if (is_d(it)) {
            wr(&w, "%s\"%s\":", first ? "" : ",", it->name);
            wr_value(&w, it);
            first = false;
        }
    }
    wr(&w, "},\"f\":[");
    first = true;
    for (size_t i = 0; i < count; i++) {
        const ems_proto_item_t *it = &items[idx[i]];
        if (is_f(it)) {
            wr(&w, "%s\"%s\"", first ? "" : ",", it->name);
            first = false;
        }
    }
    wr(&w, "]}");
    return finish_line(&w);
}

size_t ems_proto_data_fit(const ems_proto_item_t *items, size_t count, size_t max_line) {
    /* worst case fixed part + CRC suffix and newline */
    wr_t w = {0};
    wr(&w, "{\"k\":\"s\",\"v\":1,\"seq\":65535,\"t\":4294967295,\"d\":{},\"f\":[]}*XXXX\n");
    size_t used = w.len;
    size_t k = 0;
    for (; k < count; k++) {
        wr_t c = {0};
        if (is_d(&items[k])) {
            wr(&c, ",\"%s\":", items[k].name);
            wr_value(&c, &items[k]);
        } else if (is_f(&items[k])) {
            wr(&c, ",\"%s\"", items[k].name);
        }
        if (used + c.len > max_line) {
            break;
        }
        used += c.len;
    }
    return k;
}

int ems_proto_hb_line(char *buf, size_t n, const ems_hb_info_t *hb) {
    wr_t w = {.b = buf, .n = n};
    wr(&w, "{\"k\":\"hb\",\"v\":1,\"node\":%u,\"fw\":\"", (unsigned)hb->node);
    wr_escaped(&w, hb->fw != NULL ? hb->fw : "");
    wr(&w, "\",\"up\":%lu,\"wifi\":%s,\"ble\":%s,\"cfgErr\":%s,\"drop\":%lu,\"rst\":\"",
       (unsigned long)hb->up_s, hb->wifi ? "true" : "false", hb->ble ? "true" : "false",
       hb->cfg_err ? "true" : "false", (unsigned long)hb->drop);
    wr_escaped(&w, hb->rst != NULL ? hb->rst : "unknown");
    wr(&w, "\",\"wdt\":%lu}", (unsigned long)hb->wdt);
    return finish_line(&w);
}

static int hexval(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    return -1;
}

ems_err_t ems_proto_parse_host_line(const char *line, size_t len, ems_host_msg_t *out) {
    if (len > 0 && line[len - 1] == '\r') {
        len--;
    }
    const char *star = NULL;
    for (size_t i = len; i > 0; i--) {
        if (line[i - 1] == '*') {
            star = &line[i - 1];
            break;
        }
    }
    if (star == NULL || (size_t)(line + len - star) != 5) {
        return EMS_ERR_CRC;
    }
    unsigned got = 0;
    for (int i = 1; i <= 4; i++) {
        int h = hexval(star[i]);
        if (h < 0) {
            return EMS_ERR_CRC;
        }
        got = (got << 4) | (unsigned)h;
    }
    size_t jl = (size_t)(star - line);
    if (ems_crc16_ccitt_false((const uint8_t *)line, jl) != got) {
        return EMS_ERR_CRC;
    }
    cJSON *root = cJSON_ParseWithLength(line, jl);
    if (root == NULL || !cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return EMS_ERR_PARSE;
    }
    ems_err_t e = EMS_OK;
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(root, "v");
    const cJSON *k = cJSON_GetObjectItemCaseSensitive(root, "k");
    if (!cJSON_IsNumber(v) || !cJSON_IsString(k) || k->valuestring == NULL) {
        e = EMS_ERR_PARSE;
    } else if (v->valuedouble != 1.0) {
        e = EMS_ERR_VERSION;
    } else if (strcmp(k->valuestring, "hb") == 0) {
        if (out != NULL) {
            out->kind = EMS_HOST_HB;
        }
    } else {
        e = EMS_ERR_UNKNOWN;
    }
    cJSON_Delete(root);
    return e;
}

int ems_proto_http_payload(char *buf, size_t n, const ems_proto_item_t *items, size_t count) {
    uint8_t idx[EMS_MAX_CH];
    if (count > EMS_MAX_CH) {
        return -1;
    }
    for (size_t i = 0; i < count; i++) {
        size_t j = i;
        while (j > 0 && items[idx[j - 1]].ch > items[i].ch) {
            idx[j] = idx[j - 1];
            j--;
        }
        idx[j] = (uint8_t)i;
    }
    wr_t w = {.b = buf, .n = n};
    wr(&w, "{");
    bool first = true;
    for (size_t i = 0; i < count; i++) {
        const ems_proto_item_t *it = &items[idx[i]];
        if (is_d(it)) {
            wr(&w, "%s\"%s\":", first ? "" : ",", it->name);
            wr_value(&w, it);
            first = false;
        }
    }
    wr(&w, "}");
    return w.over ? -1 : (int)w.len;
}

int ems_proto_alert_raise(char *buf, size_t n, const char *title) {
    wr_t w = {.b = buf, .n = n};
    wr(&w, "{\"Type\":13,\"Title\":\"");
    wr_escaped(&w, title);
    wr(&w, "\",\"Active\":true}");
    return w.over ? -1 : (int)w.len;
}

int ems_proto_alert_end(char *buf, size_t n, int id) {
    wr_t w = {.b = buf, .n = n};
    wr(&w, "{\"Id\":%d,\"Active\":false}", id);
    return w.over ? -1 : (int)w.len;
}

void ems_proto_ble_frame(uint8_t out[9], uint8_t ch, uint8_t node, ems_status_t st, uint8_t seq,
                         float v) {
    uint32_t bits;
    if (st != EMS_ST_OK || !isfinite(v)) {
        st = (st == EMS_ST_OK) ? EMS_ST_FAULT : st;
        bits = 0x7FC00000u;
    } else {
        memcpy(&bits, &v, sizeof bits);
    }
    out[0] = ch;
    out[1] = node;
    out[2] = (uint8_t)st;
    out[3] = seq;
    out[4] = 1;
    out[5] = (uint8_t)(bits >> 24);
    out[6] = (uint8_t)(bits >> 16);
    out[7] = (uint8_t)(bits >> 8);
    out[8] = (uint8_t)bits;
}

size_t ems_proto_ble_pack(const ems_proto_item_t *items, size_t count, uint8_t node, uint16_t mtu,
                          uint8_t *out, size_t out_n, size_t *consumed) {
    size_t per = mtu > 3 ? (size_t)(mtu - 3) / EMS_BLE_FRAME_LEN : 0;
    size_t fit = out_n / EMS_BLE_FRAME_LEN;
    size_t n = count;
    if (n > per) {
        n = per;
    }
    if (n > fit) {
        n = fit;
    }
    for (size_t i = 0; i < n; i++) {
        ems_proto_ble_frame(out + i * EMS_BLE_FRAME_LEN, items[i].ch, node, items[i].st,
                            items[i].seq, items[i].value);
    }
    if (consumed != NULL) {
        *consumed = n;
    }
    return n * EMS_BLE_FRAME_LEN;
}
