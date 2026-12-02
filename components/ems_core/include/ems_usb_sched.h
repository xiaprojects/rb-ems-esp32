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
#ifndef EMS_USB_SCHED_H
#define EMS_USB_SCHED_H

#include "ems_proto.h"
#include "ems_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EMS_USB_RX_MAX 256

/* Writes up to len bytes without blocking more than the driver timeout. Returns the number of
 * bytes actually written. */
typedef size_t (*ems_usb_write_fn)(void *ctx, const uint8_t *buf, size_t len);

typedef struct {
    ems_usb_write_fn write;
    void *wctx;
    uint32_t hb_timeout_ms;
    uint16_t seq;
    uint32_t tick;
    bool need_resync;
    uint32_t tx_drop; /* lines or partial lines the driver could not take */
    uint32_t drop;    /* host lines rejected (bad CRC / JSON / version / kind / too long) */
    bool hb_seen;
    uint32_t last_hb_ms;
    char rx[EMS_USB_RX_MAX];
    size_t rx_len;
    bool rx_discard;
} ems_usb_sched_t;

void ems_usb_sched_init(ems_usb_sched_t *s, uint32_t hb_timeout_ms, ems_usb_write_fn write,
                        void *wctx);

/* Kind of the line due at the next 250 ms tick: 'd' (partial) or 's' (snapshot, every 4th tick). */
char ems_usb_sched_next_kind(const ems_usb_sched_t *s);

/* One 250 ms tick. items are the dirty items for a 'd' tick, or all configured channels for an 's'
 * tick (ascending ch). Emits the data line(s) (none for an empty 'd' tick), splitting at 1024
 * bytes, then, after a snapshot, the node heartbeat (drop is filled in here). */
void ems_usb_sched_tick(ems_usb_sched_t *s, uint32_t now_ms, const ems_proto_item_t *items,
                        size_t count, const ems_hb_info_t *hb);

/* Feeds received bytes. Complete lines are parsed. A valid host heartbeat marks the link healthy;
 * anything else is dropped and counted. */
void ems_usb_sched_rx(ems_usb_sched_t *s, const uint8_t *data, size_t n, uint32_t now_ms);

/* USB health: host connected and a valid host heartbeat within hb_timeout_ms. */
bool ems_usb_sched_healthy(const ems_usb_sched_t *s, uint32_t now_ms, bool connected);

#ifdef __cplusplus
}
#endif

#endif
