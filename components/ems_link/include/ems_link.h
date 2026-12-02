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
#ifndef EMS_LINK_H
#define EMS_LINK_H

#include "ems_config.h"
#include "ems_proto.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Starts the link manager and the enabled links (REQ-GEN-012: disabled links create no task). */
void ems_link_start(const ems_config_t *cfg);

/* ---- link manager: health registry (REQ-LNK-001) ---- */

void link_manager_init(const ems_config_t *cfg);
void link_manager_set_health(ems_link_t link, bool healthy);
bool link_manager_healthy(ems_link_t link);
bool link_manager_any_healthy(void);

/* Fills the node heartbeat (node id, fw, uptime, reported wifi/ble health, cfgErr). drop is left to
 * the USB scheduler (0 here). */
void link_manager_fill_hb(ems_hb_info_t *hb, uint32_t now_ms);

/* Health as reported in the USB heartbeat (WiFi: last POST 200 within 3 s; BLE: subscribed).
 * The policy health above is the association state for WiFi, so WiFi can be chosen before its
 * first successful POST. */
void link_manager_set_reported(ems_link_t link, bool healthy);
bool link_manager_reported(ems_link_t link);

/* True when `link` should transmit now (failover policy). USB is always allowed. */
bool link_manager_should_send(ems_link_t link);

#ifdef __cplusplus
}
#endif

#endif
