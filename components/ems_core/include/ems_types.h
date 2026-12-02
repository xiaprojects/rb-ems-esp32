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
#ifndef EMS_TYPES_H
#define EMS_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    EMS_OK = 0,
    EMS_ERR_BUS,         /* transport failed (SPI/I2C/HTTP error) */
    EMS_ERR_NO_RESPONSE, /* chip absent: all-zero / all-one frames */
    EMS_ERR_FAULT,       /* chip reports a sensor fault (e.g. MAX31855 OC/SCG/SCV) */
    EMS_ERR_TIMEOUT,     /* conversion not ready in time */
    EMS_ERR_ARG,         /* invalid parameter (gain, rate, channel, pair...) */
    EMS_ERR_CONFIG,      /* config invalid */
    EMS_ERR_OVERFLOW,    /* buffer too small */
    EMS_ERR_CRC,         /* line CRC mismatch or missing */
    EMS_ERR_PARSE,       /* malformed JSON / missing fields */
    EMS_ERR_VERSION,     /* protocol version other than 1 */
    EMS_ERR_UNKNOWN,     /* unknown message kind */
} ems_err_t;

typedef enum { EMS_ST_OK = 0, EMS_ST_FAULT = 1, EMS_ST_NOT_CONFIGURED = 2 } ems_status_t;
typedef enum { EMS_VT_FLOAT = 0, EMS_VT_INT = 1 } ems_value_type_t;

/* The three links to RB-01, in priority order. */
typedef enum { EMS_LINK_USB = 0, EMS_LINK_WIFI = 1, EMS_LINK_BLE = 2 } ems_link_t;

/* Consumers of the store dirty bits. */
#define EMS_CONS_USB (1u << 0)
#define EMS_CONS_WIFI (1u << 1)
#define EMS_CONS_BLE (1u << 2)

/* One full-duplex SPI transaction with CS asserted for its whole duration.
 * tx may be NULL (send 0x00), rx may be NULL (discard). Returns EMS_OK or EMS_ERR_BUS. */
typedef ems_err_t (*ems_spi_xfer_fn)(void *ctx, const uint8_t *tx, uint8_t *rx, size_t len);

/* I2C write-then-read to 7-bit addr. wlen or rlen may be 0. */
typedef ems_err_t (*ems_i2c_xfer_fn)(void *ctx, uint8_t addr, const uint8_t *w, size_t wlen,
                                     uint8_t *r, size_t rlen);

typedef struct {
    void (*delay_ms)(void *ctx, uint32_t ms);
    uint32_t (*now_ms)(void *ctx);
    void *ctx;
} ems_clock_t;

/* One channel value as seen by the protocol encoders. */
typedef struct {
    const char *name;
    float value;
    ems_value_type_t vt;
    ems_status_t st;
    uint8_t ch;
    uint8_t seq; /* per-channel publish counter (BLE frames) */
} ems_proto_item_t;

/* Publish callback of the sensor cycles: one call per enabled sensor, in config order. */
typedef void (*ems_publish_fn)(void *ctx, uint8_t ch, float value, ems_status_t st);

/* Returns a short static text for an error code (for logging). */
const char *ems_err_str(ems_err_t e);

#ifdef __cplusplus
}
#endif

#endif
