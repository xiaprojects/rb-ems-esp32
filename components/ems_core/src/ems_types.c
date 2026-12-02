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
#include "ems_types.h"

const char *ems_err_str(ems_err_t e) {
    switch (e) {
    case EMS_OK:
        return "ok";
    case EMS_ERR_BUS:
        return "bus error";
    case EMS_ERR_NO_RESPONSE:
        return "no response";
    case EMS_ERR_FAULT:
        return "sensor fault";
    case EMS_ERR_TIMEOUT:
        return "timeout";
    case EMS_ERR_ARG:
        return "invalid argument";
    case EMS_ERR_CONFIG:
        return "invalid config";
    case EMS_ERR_OVERFLOW:
        return "overflow";
    case EMS_ERR_CRC:
        return "crc mismatch";
    case EMS_ERR_PARSE:
        return "parse error";
    case EMS_ERR_VERSION:
        return "unsupported version";
    case EMS_ERR_UNKNOWN:
        return "unknown kind";
    }
    return "unknown";
}
