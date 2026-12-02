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
#include "ems_usb_sched.h"

#include <string.h>

void ems_usb_sched_init(ems_usb_sched_t *s, uint32_t hb_timeout_ms, ems_usb_write_fn write,
                        void *wctx) {
    memset(s, 0, sizeof *s);
    s->write = write;
    s->wctx = wctx;
    s->hb_timeout_ms = hb_timeout_ms;
}

char ems_usb_sched_next_kind(const ems_usb_sched_t *s) {
    return (s->tick % 4u) == 3u ? 's' : 'd';
}

/* After a partial write the next output starts with "\n" so the receiver resynchronises. */
static void emit(ems_usb_sched_t *s, const char *line, size_t len) {
    if (s->need_resync) {
        if (s->write(s->wctx, (const uint8_t *)"\n", 1) == 1) {
            s->need_resync = false;
        } else {
            s->tx_drop++;
            return; /* driver is still stuck: drop this line too */
        }
    }
    size_t w = s->write(s->wctx, (const uint8_t *)line, len);
    if (w < len) {
        s->tx_drop++;
        s->need_resync = true;
    }
}

void ems_usb_sched_tick(ems_usb_sched_t *s, uint32_t now_ms, const ems_proto_item_t *items,
                        size_t count, const ems_hb_info_t *hb) {
    char kind = ems_usb_sched_next_kind(s);
    char line[EMS_USB_LINE_MAX + 16];
    size_t pos = 0;
    bool emitted_any = false;
    while (pos < count || (kind == 's' && !emitted_any)) {
        size_t k = ems_proto_data_fit(items + pos, count - pos, EMS_USB_LINE_MAX);
        if (k == 0 && pos < count) {
            pos++; /* a single item that cannot fit: cannot happen with names <= 23 chars */
            continue;
        }
        int n = ems_proto_data_line(line, sizeof line, kind, s->seq, now_ms, items + pos, k);
        if (n > 0 && (size_t)n <= EMS_USB_LINE_MAX) {
            emit(s, line, (size_t)n);
            s->seq++;
        }
        emitted_any = true;
        pos += k;
        if (pos >= count) {
            break;
        }
    }
    if (kind == 's' && hb != NULL) {
        ems_hb_info_t h = *hb;
        h.drop = s->drop;
        int n = ems_proto_hb_line(line, sizeof line, &h);
        if (n > 0) {
            emit(s, line, (size_t)n);
        }
    }
    s->tick++;
}

static void rx_line(ems_usb_sched_t *s, uint32_t now_ms) {
    ems_host_msg_t m;
    if (ems_proto_parse_host_line(s->rx, s->rx_len, &m) == EMS_OK && m.kind == EMS_HOST_HB) {
        s->hb_seen = true;
        s->last_hb_ms = now_ms;
    } else {
        s->drop++;
    }
}

void ems_usb_sched_rx(ems_usb_sched_t *s, const uint8_t *data, size_t n, uint32_t now_ms) {
    for (size_t i = 0; i < n; i++) {
        char c = (char)data[i];
        if (c == '\n') {
            if (s->rx_discard) {
                s->rx_discard = false;
            } else if (s->rx_len > 0) {
                rx_line(s, now_ms);
            }
            s->rx_len = 0;
        } else if (!s->rx_discard) {
            if (s->rx_len >= EMS_USB_RX_MAX) {
                s->rx_discard = true; /* too long: skip to the next newline, count one drop */
                s->rx_len = 0;
                s->drop++;
            } else {
                s->rx[s->rx_len++] = c;
            }
        }
    }
}

bool ems_usb_sched_healthy(const ems_usb_sched_t *s, uint32_t now_ms, bool connected) {
    return connected && s->hb_seen && (uint32_t)(now_ms - s->last_hb_ms) <= s->hb_timeout_ms;
}
