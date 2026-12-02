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
#ifndef EMS_MAX3185X_H
#define EMS_MAX3185X_H

#include "ems_config.h"
#include "ems_decode.h"
#include "ems_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EMS_MAX31856_TYPE_K 0x03
#define EMS_MAX31856_TYPE_J 0x02
#define EMS_MAX31856_TYPE_T 0x07

typedef struct {
    ems_spi_xfer_fn xfer;
    void *ctx;
} ems_spi_dev_t;

/* Chip select callback: level 1 = released, 0 = asserted. */
typedef void (*ems_cs_set_fn)(void *ctx, int level);

/* Manual CS transaction: cs(1), cs(0), xfer, cs(1). Returns the xfer result and always releases
 * CS, also when the transfer fails. */
ems_err_t ems_spi_cs_xfer(ems_cs_set_fn cs, void *cs_ctx, ems_spi_xfer_fn xfer, void *xfer_ctx,
                          const uint8_t *tx, uint8_t *rx, size_t len);

/* MAX31855: one 4 byte read. 0x00000000 and 0xFFFFFFFF give EMS_ERR_NO_RESPONSE, a fault bit
 * gives EMS_ERR_FAULT. r (optional) receives the decoded frame when the chip answered. */
ems_err_t ems_max31855_read_full(const ems_spi_dev_t *d, max31855_result_t *r);
ems_err_t ems_max31855_read(const ems_spi_dev_t *d, double *temp_c);

/* MAX31856: CR0 = 0x80 (auto conversion), CR1 low nibble = type, high nibble preserved. */
ems_err_t ems_max31856_init(const ems_spi_dev_t *d, uint8_t tc_type);

/* MAX31856 cycle read: verifies CR0/CR1 and re-initialises on mismatch (*reinit = true, result
 * EMS_ERR_FAULT), then reads the LTC. 0x000000 and 0x7FFFFF give EMS_ERR_NO_RESPONSE. */
ems_err_t ems_max31856_read(const ems_spi_dev_t *d, uint8_t tc_type, double *temp_c, bool *reinit);

/* ---- bank cycle ---- */

typedef struct {
    ems_tc_chip_t chip;
    uint8_t tc_type;
    uint8_t ch;
    bool enabled;
    double r0, r0_offset;
    ems_spi_dev_t dev;
} ems_tc_sensor_t;

/* Reports the outcome of every read: idx = sensor index in the bank, err = EMS_OK or the failure,
 * reinit = the MAX31856 was re-initialised, detail = fault text (MAX31855) or NULL. */
typedef void (*ems_tc_event_fn)(void *ctx, size_t idx, ems_err_t err, bool reinit,
                                const char *detail);

typedef struct {
    const ems_tc_sensor_t *sensors;
    size_t n;
    const ems_clock_t *clk;
    ems_tc_event_fn event; /* optional */
    void *event_ctx;
} ems_tc_bank_t;

/* Initialises every enabled MAX31856 of the bank (task start). Failures are reported via event. */
void ems_tc_bank_init(const ems_tc_bank_t *bank);

/* One cycle over the enabled sensors in order: read, scale, publish OK or FAULT. A failing sensor
 * never stops the others. 20 ms pause between sensors. */
void ems_tc_bank_cycle(const ems_tc_bank_t *bank, ems_publish_fn publish, void *ctx);

#ifdef __cplusplus
}
#endif

#endif
