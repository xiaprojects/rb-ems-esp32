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
#ifndef EMS_DEBOUNCE_H
#define EMS_DEBOUNCE_H

#include "ems_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t n_required; /* consecutive equal samples needed */
    uint8_t count;
    int candidate;
    int stable;
    bool valid; /* a stable state has been accepted */
} ems_debounce_t;

/* Feeds one sample (0/1). Returns true when `stable` changed, or on the first accepted state. */
bool ems_debounce_feed(ems_debounce_t *d, int level);

/* Publish decision of the discrete task: on a change, or when resend_ms elapsed since the last
 * publish. */
bool ems_disc_should_publish(bool changed, uint32_t now_ms, uint32_t last_ms, uint32_t resend_ms);

/* Logical value of a pin level: activeLow ? !level : level (0/1). */
int ems_disc_logical(int level, bool active_low);

#ifdef __cplusplus
}
#endif

#endif
