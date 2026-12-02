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
#ifndef EMS_STORE_CORE_H
#define EMS_STORE_CORE_H

#include "ems_config.h"
#include "ems_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EMS_STALE_DEFAULT_MS 3000u

typedef struct {
    char name[24];
    char title[32];
    ems_value_type_t vt;
    bool configured;
    bool published; /* at least one publish since boot */
    float value;
    ems_status_t status;
    uint8_t seq;
    uint32_t updated_ms;
    uint32_t stale_ms; /* 3 x the channel's actual period (REQ-STO-004) */
    uint32_t dirty;    /* EMS_CONS_* bitmask */
} ems_store_entry_t;

/* Table logic of the store, no locking and no clock of its own: the IDF component adds the
 * mutex and passes the time in. */
typedef struct {
    ems_store_entry_t e[EMS_MAX_CH];
} ems_store_core_t;

/* Marks the enabled channels of cfg as configured and sets their staleness limits. */
void ems_store_core_init(ems_store_core_t *s, const ems_config_t *cfg);

/* Sets the staleness limit of one channel (ADC cycle length is only known to the ADC task). */
void ems_store_core_set_stale(ems_store_core_t *s, uint8_t ch, uint32_t stale_ms);

/* Stores a value and sets the dirty bit of every consumer. Unknown channels are ignored. */
void ems_store_core_publish(ems_store_core_t *s, uint8_t ch, float value, ems_status_t st,
                            uint32_t now_ms);

/* Refreshes the timestamp of a channel without marking it dirty (discretes: staleness refresh).
 * Ignored before the first publish. */
void ems_store_core_touch(ems_store_core_t *s, uint8_t ch, uint32_t now_ms);

/* Collects the items dirty for one consumer (ascending ch) and clears only that bit. A channel
 * never published, or not updated for stale_ms, is reported FAULT. Returns the item count. */
size_t ems_store_core_take_dirty(ems_store_core_t *s, uint32_t consumer, uint32_t now_ms,
                                 ems_proto_item_t *out, size_t max);

/* All configured channels (ascending ch). Clears the dirty bit of the USB consumer only when
 * clear_consumer != 0 (the snapshot replaces the partial line). */
size_t ems_store_core_snapshot(ems_store_core_t *s, uint32_t clear_consumer, uint32_t now_ms,
                               ems_proto_item_t *out, size_t max);

#ifdef __cplusplus
}
#endif

#endif
