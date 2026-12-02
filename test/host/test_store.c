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
#include <string.h>

#include "ems_config.h"
#include "ems_store_core.h"
#include "unity.h"

static ems_store_core_t s;
static ems_config_t cfg;

void setUp(void) {
    memset(&cfg, 0, sizeof cfg);
    cfg.n_tc = 2;
    cfg.tc[0].id = (ems_ident_t){.ch = 0, .enabled = true, .name = "egt1", .title = "EGT 1"};
    cfg.tc[1].id = (ems_ident_t){.ch = 5, .enabled = true, .name = "cht2", .title = "CHT 2"};
    cfg.n_disc = 1;
    cfg.disc[0].id = (ems_ident_t){.ch = 40, .enabled = true, .name = "gear", .title = "gear"};
    cfg.rpm.present = true;
    cfg.rpm.window_ms = 250;
    cfg.rpm.id = (ems_ident_t){.ch = 32, .enabled = true, .name = "rpm", .title = "rpm"};
    ems_store_core_init(&s, &cfg);
}
void tearDown(void) {
}

// #1 REQ-STO-001 REQ-STO-002
void test_publish_sets_dirty_for_all_take_clears_one(void) {
    ems_proto_item_t it[8];
    ems_store_core_publish(&s, 0, 700.5f, EMS_ST_OK, 100);
    ems_store_core_publish(&s, 5, 90.0f, EMS_ST_OK, 100);
    ems_store_core_publish(&s, 17, 1.0f, EMS_ST_OK, 100); /* not configured: ignored */
    TEST_ASSERT_EQUAL(2, ems_store_core_take_dirty(&s, EMS_CONS_USB, 200, it, 8));
    TEST_ASSERT_EQUAL_UINT8(0, it[0].ch);
    TEST_ASSERT_EQUAL_UINT8(5, it[1].ch);
    TEST_ASSERT_EQUAL_FLOAT(700.5f, it[0].value);
    TEST_ASSERT_EQUAL(0, ems_store_core_take_dirty(&s, EMS_CONS_USB, 200, it, 8));
    TEST_ASSERT_EQUAL(2, ems_store_core_take_dirty(&s, EMS_CONS_WIFI, 200, it, 8));
    TEST_ASSERT_EQUAL(2, ems_store_core_take_dirty(&s, EMS_CONS_BLE, 200, it, 8));
    TEST_ASSERT_EQUAL(0, ems_store_core_take_dirty(&s, EMS_CONS_BLE, 200, it, 8));
}

// #1 REQ-STO-001
void test_seq_increments_per_publish(void) {
    ems_proto_item_t it[8];
    ems_store_core_publish(&s, 0, 1.0f, EMS_ST_OK, 0);
    ems_store_core_publish(&s, 0, 2.0f, EMS_ST_OK, 10);
    ems_store_core_take_dirty(&s, EMS_CONS_BLE, 20, it, 8);
    TEST_ASSERT_EQUAL_UINT8(2, it[0].seq);
}

// #1 REQ-STO-004
void test_stale_entry_reported_fault(void) {
    ems_proto_item_t it[8];
    ems_store_core_publish(&s, 0, 700.0f, EMS_ST_OK, 1000);
    TEST_ASSERT_EQUAL(1, ems_store_core_take_dirty(&s, EMS_CONS_USB, 4000, it, 8));
    TEST_ASSERT_EQUAL(EMS_ST_OK, it[0].st); /* exactly 3 s: still fresh */
    ems_store_core_publish(&s, 0, 700.0f, EMS_ST_OK, 1000);
    TEST_ASSERT_EQUAL(1, ems_store_core_take_dirty(&s, EMS_CONS_USB, 4001, it, 8));
    TEST_ASSERT_EQUAL(EMS_ST_FAULT, it[0].st);
    /* RPM: 3 x window = 750 ms */
    ems_store_core_publish(&s, 32, 2400.0f, EMS_ST_OK, 1000);
    size_t n = ems_store_core_snapshot(&s, 0, 1750, it, 8);
    TEST_ASSERT_EQUAL(4, n);
    TEST_ASSERT_EQUAL_UINT8(32, it[2].ch);
    TEST_ASSERT_EQUAL(EMS_ST_OK, it[2].st);
    n = ems_store_core_snapshot(&s, 0, 1751, it, 8);
    TEST_ASSERT_EQUAL(EMS_ST_FAULT, it[2].st);
}

// #1 REQ-STO-004
void test_never_published_is_fault_and_snapshot_has_all_configured(void) {
    ems_proto_item_t it[8];
    size_t n = ems_store_core_snapshot(&s, EMS_CONS_USB, 0, it, 8);
    TEST_ASSERT_EQUAL(4, n);
    for (size_t i = 0; i < n; i++) {
        TEST_ASSERT_EQUAL(EMS_ST_FAULT, it[i].st);
    }
    ems_store_core_set_stale(&s, 0, 10000);
    ems_store_core_publish(&s, 0, 5.0f, EMS_ST_OK, 0);
    ems_store_core_snapshot(&s, EMS_CONS_USB, 9000, it, 8);
    TEST_ASSERT_EQUAL(EMS_ST_OK, it[0].st);
}

// #1 REQ-STO-002
void test_snapshot_clears_usb_dirty(void) {
    ems_proto_item_t it[8];
    ems_store_core_publish(&s, 0, 1.0f, EMS_ST_OK, 0);
    ems_store_core_snapshot(&s, EMS_CONS_USB, 10, it, 8);
    TEST_ASSERT_EQUAL(0, ems_store_core_take_dirty(&s, EMS_CONS_USB, 10, it, 8));
    TEST_ASSERT_EQUAL(1, ems_store_core_take_dirty(&s, EMS_CONS_WIFI, 10, it, 8));
}

// #1 REQ-STO-001
void test_disabled_channel_not_configured(void) {
    cfg.tc[1].id.enabled = false;
    ems_store_core_init(&s, &cfg);
    ems_proto_item_t it[8];
    ems_store_core_publish(&s, 5, 1.0f, EMS_ST_OK, 0);
    TEST_ASSERT_EQUAL(3, ems_store_core_snapshot(&s, 0, 0, it, 8));
}

// #7 REQ-DSC-002: touch refreshes staleness without a dirty bit
void test_touch_refreshes_without_dirty(void) {
    ems_proto_item_t it[8];
    ems_store_core_touch(&s, 40, 0); /* before the first publish: ignored */
    ems_store_core_publish(&s, 40, 1.0f, EMS_ST_OK, 0);
    ems_store_core_take_dirty(&s, EMS_CONS_USB, 0, it, 8);
    ems_store_core_touch(&s, 40, 2900);
    TEST_ASSERT_EQUAL(0, ems_store_core_take_dirty(&s, EMS_CONS_USB, 3000, it, 8));
    ems_store_core_snapshot(&s, 0, 5800, it, 8);
    TEST_ASSERT_EQUAL_UINT8(40, it[3].ch);
    TEST_ASSERT_EQUAL(EMS_ST_OK, it[3].st); /* 2.9 s since the touch */
    ems_store_core_snapshot(&s, 0, 5901, it, 8);
    TEST_ASSERT_EQUAL(EMS_ST_FAULT, it[3].st);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_publish_sets_dirty_for_all_take_clears_one);
    RUN_TEST(test_seq_increments_per_publish);
    RUN_TEST(test_stale_entry_reported_fault);
    RUN_TEST(test_never_published_is_fault_and_snapshot_has_all_configured);
    RUN_TEST(test_snapshot_clears_usb_dirty);
    RUN_TEST(test_disabled_channel_not_configured);
    RUN_TEST(test_touch_refreshes_without_dirty);
    return UNITY_END();
}
