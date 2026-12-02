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
#ifndef EMS_RPM_TASK_H
#define EMS_RPM_TASK_H

#include "ems_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Starts the `rpm` task when an RPM input is configured and enabled. If the PCNT set-up fails the
 * channel is published FAULT every window (reason logged once). */
void ems_rpm_start(const ems_config_t *cfg);

/* Latest smoothed RPM (for the WiFi send rule, WP07). Returns false before the first value. */
bool ems_rpm_latest(int *rpm);

#ifdef __cplusplus
}
#endif

#endif
