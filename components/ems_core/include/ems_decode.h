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
#ifndef EMS_DECODE_H
#define EMS_DECODE_H

#include "ems_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    double tc_c;       /* thermocouple temperature, -500 when fault (parity with rb-ems-go) */
    double internal_c; /* cold junction / internal temperature */
    bool fault;
    bool oc, scg, scv; /* open circuit, short to GND, short to VCC */
} max31855_result_t;

/* Decodes a MAX31855 32-bit frame (port of rb-ems-go main/egt.go decodeMAX31855). */
max31855_result_t ems_decode_max31855(uint32_t raw);

/* Status text of a MAX31855 result: "FAULT" plus " (Short to VCC)", " (Short to GND)",
 * " (Open Circuit)" in that order. Empty when no fault. */
void ems_max31855_status_text(const max31855_result_t *r, char *out, size_t n);

/* Decodes the 3 LTC bytes of the MAX31856 (19 bit signed, LSB 0.0078125 degC). */
double ems_decode_max31856_ltc(const uint8_t b[3]);

#ifdef __cplusplus
}
#endif

#endif
