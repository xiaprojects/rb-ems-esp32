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
#include <math.h>
#include <string.h>

#include "ems_linkpolicy.h"
#include "ems_proto.h"
#include "unity.h"

void setUp(void) {
}
void tearDown(void) {
}

// #9 AC1  REQ-BLE-003
void test_frame_goldens(void) {
    uint8_t f[9];
    static const uint8_t g1[] = {0x00, 0x04, 0x00, 0x07, 0x01, 0x44, 0x32, 0x20, 0x00};
    static const uint8_t g2[] = {0x20, 0x04, 0x00, 0xFF, 0x01, 0x45, 0x19, 0x20, 0x00};
    static const uint8_t g3[] = {0x02, 0x04, 0x01, 0x01, 0x01, 0x7F, 0xC0, 0x00, 0x00};
    ems_proto_ble_frame(f, 0, 4, EMS_ST_OK, 7, 712.5f);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(g1, f, 9);
    ems_proto_ble_frame(f, 32, 4, EMS_ST_OK, 255, 2450.0f);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(g2, f, 9);
    ems_proto_ble_frame(f, 2, 4, EMS_ST_FAULT, 1, NAN);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(g3, f, 9);
    /* a FAULT keeps NaN even when a stale number is passed; OK + NaN becomes FAULT */
    ems_proto_ble_frame(f, 2, 4, EMS_ST_FAULT, 1, 5.0f);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(g3, f, 9);
    ems_proto_ble_frame(f, 2, 4, EMS_ST_OK, 1, NAN);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(g3, f, 9);
}

// #9 AC2
void test_packing(void) {
    ems_proto_item_t it[30];
    memset(it, 0, sizeof it);
    for (int i = 0; i < 30; i++) {
        it[i].ch = (uint8_t)i;
        it[i].value = (float)i;
    }
    uint8_t out[300];
    size_t used;
    size_t n = ems_proto_ble_pack(it, 30, 4, 247, out, sizeof out, &used);
    TEST_ASSERT_EQUAL(27, used);
    TEST_ASSERT_EQUAL(27 * 9, n);
    TEST_ASSERT_EQUAL_UINT8(26, out[26 * 9]);
    n = ems_proto_ble_pack(it + 27, 3, 4, 247, out, sizeof out, &used);
    TEST_ASSERT_EQUAL(3, used);
    TEST_ASSERT_EQUAL(27, n);
    TEST_ASSERT_EQUAL_UINT8(27, out[0]);
    n = ems_proto_ble_pack(it, 30, 4, 23, out, sizeof out, &used);
    TEST_ASSERT_EQUAL(2, used);
    TEST_ASSERT_EQUAL(18, n);
}

// #9 AC4: BLE sends only in the [0,0,x] rows of FAILOVER (policy reuse)
void test_ble_policy_rows(void) {
    static const bool rows[][3] = {{1, 1, 1}, {1, 0, 0}, {0, 1, 0},
                                   {0, 1, 1}, {0, 0, 0}, {0, 0, 1}};
    static const bool want[] = {false, false, false, false, true, true};
    for (size_t i = 0; i < 6; i++) {
        TEST_ASSERT_EQUAL(want[i], ems_link_should_send(EMS_LINK_FAILOVER, EMS_LINK_BLE, rows[i]));
        TEST_ASSERT_TRUE(ems_link_should_send(EMS_LINK_ALL, EMS_LINK_BLE, rows[i]));
    }
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_frame_goldens);
    RUN_TEST(test_packing);
    RUN_TEST(test_ble_policy_rows);
    return UNITY_END();
}
