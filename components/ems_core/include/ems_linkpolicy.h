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
#ifndef EMS_LINKPOLICY_H
#define EMS_LINKPOLICY_H

#include "ems_config.h"
#include "ems_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Which links transmit (REQ-LNK-010). healthy = {USB, WIFI, BLE}; the WiFi entry is the
 * association state. ALL: every link. FAILOVER: USB always, WiFi iff USB is unhealthy, BLE iff USB
 * and WiFi are both unhealthy. */
bool ems_link_should_send(ems_link_mode_t mode, ems_link_t link, const bool healthy[3]);

/* Reconnect back-off: 1 s, doubling up to 30 s. cur_ms = 0 starts the sequence. */
uint32_t ems_backoff_next_ms(uint32_t cur_ms);

#ifdef __cplusplus
}
#endif

#endif
