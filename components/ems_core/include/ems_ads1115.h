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
#ifndef EMS_ADS1115_H
#define EMS_ADS1115_H

#include "ems_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    ems_i2c_xfer_fn xfer;
    void *ctx;
    const ems_clock_t *clk;
} ems_i2c_bus_t;

typedef struct {
    uint8_t addr;
    int channel;
    int channel_neg; /* -1 = single-ended */
    int gain_mv;     /* full scale: 6144 4096 2048 1024 512 256 */
    int dr_sps;      /* 8 16 32 64 128 250 475 860 */
    bool clamp0;     /* clamp negative single-ended readings to 0 */
} ems_ads1115_opts_t;

/* Table lookups. EMS_ERR_ARG for values not in the datasheet tables. */
ems_err_t ems_ads1115_gain(int gain_mv, uint16_t *bits, double *lsb_volts);
ems_err_t ems_ads1115_rate(int dr_sps, uint16_t *bits, uint32_t *conv_ms);
ems_err_t ems_ads1115_mux(int channel, int channel_neg, uint16_t *bits);

/* Single-shot conversion: write config, wait, poll OS, read the result. Returns volts.
 * Invalid options give EMS_ERR_ARG with no bus traffic. Not ready in time: EMS_ERR_TIMEOUT.
 * Transport error or NACK: EMS_ERR_BUS. */
ems_err_t ems_ads1115_read(const ems_i2c_bus_t *b, const ems_ads1115_opts_t *o, double *volts);

#ifdef __cplusplus
}
#endif

#endif
