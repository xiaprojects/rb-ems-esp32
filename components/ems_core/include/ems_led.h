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
#ifndef EMS_LED_H
#define EMS_LED_H

#include "ems_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    EMS_LED_SLOW = 0,   /* 1 Hz: at least one link healthy */
    EMS_LED_FAST = 1,   /* 5 Hz: no link healthy */
    EMS_LED_SOLID = 2,  /* cfgErr */
    EMS_LED_DOUBLE = 3, /* any channel FAULT */
} ems_led_pattern_t;

/* Precedence: cfgErr (solid) > no healthy link (fast) > any FAULT (double) > healthy (slow). */
ems_led_pattern_t ems_led_pattern(bool any_healthy, bool cfg_err, bool any_fault);

/* LED level at tick (100 ms units) for a pattern. Slow: 500 ms on / 500 ms off. Fast: 100 ms on /
 * 100 ms off. Double: two 100 ms flashes then 700 ms off (1 s period). */
bool ems_led_level(ems_led_pattern_t p, uint32_t tick100);

#ifdef __cplusplus
}
#endif

#endif
