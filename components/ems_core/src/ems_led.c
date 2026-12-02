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
#include "ems_led.h"

ems_led_pattern_t ems_led_pattern(bool any_healthy, bool cfg_err, bool any_fault) {
    if (cfg_err) {
        return EMS_LED_SOLID;
    }
    if (!any_healthy) {
        return EMS_LED_FAST;
    }
    return any_fault ? EMS_LED_DOUBLE : EMS_LED_SLOW;
}

bool ems_led_level(ems_led_pattern_t p, uint32_t tick100) {
    switch (p) {
    case EMS_LED_SOLID:
        return true;
    case EMS_LED_FAST:
        return (tick100 & 1u) == 0;
    case EMS_LED_DOUBLE: {
        uint32_t t = tick100 % 10u;
        return t == 0 || t == 2;
    }
    case EMS_LED_SLOW:
        return ((tick100 / 5u) & 1u) == 0;
    }
    return false;
}
