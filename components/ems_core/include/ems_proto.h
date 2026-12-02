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
#ifndef EMS_PROTO_H
#define EMS_PROTO_H

#include "ems_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Longest USB line including "*XXXX\n" (REQ-USB / link-protocol section 3). */
#define EMS_USB_LINE_MAX 1024

typedef struct {
    uint8_t node;
    const char *fw; /* "<version>+<build>" */
    uint32_t up_s;
    bool wifi, ble, cfg_err;
    uint32_t drop;   /* host lines rejected since boot */
    const char *rst; /* last reset reason, e.g. "poweron" */
    uint32_t wdt;    /* WDT / brown-out resets since this image was marked valid */
} ems_hb_info_t;

typedef enum { EMS_HOST_HB = 1 } ems_host_kind_t;
typedef struct {
    ems_host_kind_t kind;
} ems_host_msg_t;

/* Builds one data line "<json>*XXXX\n" (kind 'd' partial or 's' snapshot) from items in any order:
 * they are sorted by ascending ch. OK items with a finite value go to "d", FAULT items and
 * NaN/Inf values go to "f", NOT_CONFIGURED items are left out. Returns the bytes written (without
 * NUL), or -1 when the buffer is too small. */
int ems_proto_data_line(char *buf, size_t n, char kind, uint16_t seq, uint32_t t_ms,
                        const ems_proto_item_t *items, size_t count);

/* Number of leading items (already in ascending ch order) whose data line fits in max_line bytes
 * (including "*XXXX\n"). 0 when not even one item fits. */
size_t ems_proto_data_fit(const ems_proto_item_t *items, size_t count, size_t max_line);

/* Builds the node heartbeat line "<json>*XXXX\n". Returns bytes written or -1. */
int ems_proto_hb_line(char *buf, size_t n, const ems_hb_info_t *hb);

/* Parses one received line (without '\n'; a trailing '\r' is tolerated): checks the CRC, v == 1
 * and k == "hb". Errors: EMS_ERR_CRC, EMS_ERR_PARSE, EMS_ERR_VERSION, EMS_ERR_UNKNOWN. */
ems_err_t ems_proto_parse_host_line(const char *line, size_t len, ems_host_msg_t *out);

/* HTTP /setEMS body: {"name":value,...}, ascending ch, OK items only, floats %.3f, ints %d.
 * Returns bytes written (without NUL), or -1 on overflow. */
int ems_proto_http_payload(char *buf, size_t n, const ems_proto_item_t *items, size_t count);

/* /alert bodies: {"Type":13,"Title":"<title>","Active":true} and {"Id":n,"Active":false}. The title
 * is JSON-escaped. Return bytes written or -1. */
int ems_proto_alert_raise(char *buf, size_t n, const char *title);
int ems_proto_alert_end(char *buf, size_t n, int id);

/* BLE value frame: [ch][node][status][seq][type = 1][float32 big-endian], 9 bytes. A FAULT (or
 * non-finite) value is sent with status 1 and the canonical NaN 0x7FC00000. */
#define EMS_BLE_FRAME_LEN 9
void ems_proto_ble_frame(uint8_t out[9], uint8_t ch, uint8_t node, ems_status_t st, uint8_t seq,
                         float v);

/* Packs min(count, (mtu - 3) / 9) frames from items into out (out_n bytes). Returns the bytes
 * written and sets *consumed to the number of items packed. */
size_t ems_proto_ble_pack(const ems_proto_item_t *items, size_t count, uint8_t node, uint16_t mtu,
                          uint8_t *out, size_t out_n, size_t *consumed);

#ifdef __cplusplus
}
#endif

#endif
