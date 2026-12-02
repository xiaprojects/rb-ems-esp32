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
#ifndef EMS_PLATFORM_H
#define EMS_PLATFORM_H

#include "ems_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Milliseconds since boot (wraps at 2^32). */
uint32_t ems_now_ms(void);

/* Clock for ems_core: delay_ms uses vTaskDelay, now_ms uses ems_now_ms. */
const ems_clock_t *ems_clock(void);

/* Task watchdog wrapper. Every task registers once (returns its id, or -1) and feeds once per
 * loop iteration. The masks let the image validation (WP09) see whether every task is alive. */
int ems_wdt_register(const char *name);
void ems_wdt_feed(int id);
uint32_t ems_wdt_expected_mask(void);
uint32_t ems_wdt_fed_mask(void);

/* Forgets which tasks have fed the watchdog (start of the validation window). */
void ems_wdt_clear_fed(void);

/* Logs the stack high-water mark of every registered task and the heap (warns below 512 bytes). */
void ems_diag_log(void);

/* NVS + reset reason bookkeeping (REQ-SYS-003). Call first in app_main. */
void ems_sys_init(void);
const char *ems_sys_reset_reason_str(void);
uint32_t ems_sys_wdt_resets(void);

/* REQ-SYS-001: when the running image is pending verification, starts the 60 s validation timer
 * (call after every task has been created). */
void ems_sys_start_validation(void);

/* Set once at boot by app_main: the shipped fallback config is in use (WP00 cfgErr). */
void ems_platform_set_cfg_err(bool v);
bool ems_platform_cfg_err(void);

/* Rate limiter for fault logs (REQ-GEN-020): returns true at most once per interval_ms per
 * *last_ms. */
bool ems_log_ratelimit(uint32_t *last_ms, uint32_t interval_ms);

#ifdef __cplusplus
}
#endif

#endif
