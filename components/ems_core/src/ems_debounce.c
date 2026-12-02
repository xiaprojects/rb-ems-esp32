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
#include "ems_debounce.h"

bool ems_debounce_feed(ems_debounce_t *d, int level) {
    if (d->count > 0 && level == d->candidate) {
        if (d->count < 255) {
            d->count++;
        }
    } else {
        d->candidate = level;
        d->count = 1;
    }
    if (d->count >= d->n_required && (!d->valid || d->candidate != d->stable)) {
        d->stable = d->candidate;
        d->valid = true;
        return true;
    }
    return false;
}

bool ems_disc_should_publish(bool changed, uint32_t now_ms, uint32_t last_ms, uint32_t resend_ms) {
    return changed || (uint32_t)(now_ms - last_ms) >= resend_ms;
}

int ems_disc_logical(int level, bool active_low) {
    return active_low ? (level == 0 ? 1 : 0) : (level != 0 ? 1 : 0);
}
