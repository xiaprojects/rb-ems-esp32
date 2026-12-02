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
#ifndef EMS_STORE_H
#define EMS_STORE_H

#include "ems_config.h"
#include "ems_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Marks the configured channels. Call once, before the tasks start. */
void ems_store_init(const ems_config_t *cfg);

/* Publishes one channel value (all consumers dirty). Thread safe, never blocks for long. */
void ems_store_publish(uint8_t ch, float value, ems_status_t st);

/* Refreshes a channel timestamp without setting dirty bits (staleness refresh). */
void ems_store_touch(uint8_t ch);

/* Items dirty for one consumer (EMS_CONS_*), ascending ch. Clears only that bit. */
size_t ems_store_take_dirty(uint32_t consumer, ems_proto_item_t *out, size_t max);

/* All configured channels, ascending ch. Clears the dirty bit of `clear_consumer` (0 = none). */
size_t ems_store_snapshot(uint32_t clear_consumer, ems_proto_item_t *out, size_t max);

/* Sets a channel staleness limit (ADC cycle length). */
void ems_store_set_stale(uint8_t ch, uint32_t stale_ms);

/* Adapter for ems_publish_fn: ctx is unused. */
void ems_store_publish_cb(void *ctx, uint8_t ch, float value, ems_status_t st);

#ifdef __cplusplus
}
#endif

#endif
