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
#ifndef EMS_SYS_H
#define EMS_SYS_H

#include "ems_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Decision of the 60 s image validation (REQ-SYS-001): true only when at least one task is
 * expected, every expected task has fed the watchdog, and the config loaded without cfgErr. */
bool ems_sys_image_ok(uint32_t tasks_fed_mask, uint32_t expected_mask, bool cfg_err);

/* True for the reset reasons counted in the NVS `wdt_resets` (REQ-SYS-003): task WDT, interrupt
 * WDT, other WDT and brown-out. reason is an esp_reset_reason_t value mapped by the caller to
 * these codes: 0 other, 1 task_wdt, 2 int_wdt, 3 wdt, 4 brownout. */
bool ems_sys_reset_is_wdt(int reason_class);

#ifdef __cplusplus
}
#endif

#endif
