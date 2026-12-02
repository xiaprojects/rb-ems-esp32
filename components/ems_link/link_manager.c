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
#include "ems_link.h"
#include "ems_linkpolicy.h"
#include "ems_platform.h"
#include "link_internal.h"

static volatile bool s_healthy[3];
static volatile bool s_reported[3];
static ems_link_mode_t s_mode;
static const ems_config_t *s_cfg;

void link_manager_init(const ems_config_t *cfg) {
    s_mode = cfg->link_mode;
    s_cfg = cfg;
}

void link_manager_set_health(ems_link_t link, bool healthy) {
    if ((int)link >= 0 && (int)link < 3) {
        s_healthy[link] = healthy;
    }
}

bool link_manager_healthy(ems_link_t link) {
    return (int)link >= 0 && (int)link < 3 && s_healthy[link];
}

bool link_manager_any_healthy(void) {
    return s_healthy[0] || s_healthy[1] || s_healthy[2];
}

void link_manager_set_reported(ems_link_t link, bool healthy) {
    if ((int)link >= 0 && (int)link < 3) {
        s_reported[link] = healthy;
    }
}

bool link_manager_reported(ems_link_t link) {
    return (int)link >= 0 && (int)link < 3 && s_reported[link];
}

bool link_manager_should_send(ems_link_t link) {
    bool h[3] = {s_healthy[0], s_healthy[1], s_healthy[2]};
    return ems_link_should_send(s_mode, link, h);
}

void link_manager_fill_hb(ems_hb_info_t *hb, uint32_t now_ms) {
    hb->node = (uint8_t)s_cfg->node_id;
    hb->fw = EMS_FW_VERSION "+" EMS_FW_BUILD;
    hb->up_s = now_ms / 1000;
    hb->wifi = s_reported[EMS_LINK_WIFI];
    hb->ble = s_reported[EMS_LINK_BLE];
    hb->cfg_err = ems_platform_cfg_err();
    hb->drop = 0;
    hb->rst = ems_sys_reset_reason_str();
    hb->wdt = ems_sys_wdt_resets();
}

void ems_link_start(const ems_config_t *cfg) {
    link_manager_init(cfg);
    link_usb_start(cfg);
    link_wifi_start(cfg);
    link_ble_start(cfg);
}
