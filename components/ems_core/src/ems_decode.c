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
#include "ems_decode.h"

#include <stdio.h>

max31855_result_t ems_decode_max31855(uint32_t raw) {
    max31855_result_t r;
    r.fault = (raw & 0x00010000u) != 0;
    r.scv = (raw & 0x4u) != 0;
    r.scg = (raw & 0x2u) != 0;
    r.oc = (raw & 0x1u) != 0;

    uint16_t tc14 = (uint16_t)((raw >> 18) & 0x3FFFu);
    if ((tc14 & 0x2000u) != 0) {
        tc14 |= 0xC000u; /* sign extend */
    }
    r.tc_c = (double)(int16_t)tc14 * 0.25;

    uint16_t i12 = (uint16_t)((raw >> 4) & 0xFFFu);
    if ((i12 & 0x800u) != 0) {
        i12 |= 0xF000u;
    }
    r.internal_c = (double)(int16_t)i12 * 0.0625;

    if (r.fault) {
        r.tc_c = -500.0;
    }
    return r;
}

void ems_max31855_status_text(const max31855_result_t *r, char *out, size_t n) {
    if (n == 0) {
        return;
    }
    out[0] = '\0';
    if (!r->fault) {
        return;
    }
    (void)snprintf(out, n, "FAULT%s%s%s", r->scv ? " (Short to VCC)" : "",
                   r->scg ? " (Short to GND)" : "", r->oc ? " (Open Circuit)" : "");
}

double ems_decode_max31856_ltc(const uint8_t b[3]) {
    int32_t raw = (int32_t)(((uint32_t)b[0] << 16) | ((uint32_t)b[1] << 8) | (uint32_t)b[2]);
    int32_t code19 = raw >> 5;
    if ((code19 & (1 << 18)) != 0) {
        code19 -= (1 << 19);
    }
    return (double)code19 * 0.0078125;
}
