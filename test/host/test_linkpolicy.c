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
#include "ems_linkpolicy.h"
#include "unity.h"

void setUp(void) {
}
void tearDown(void) {
}

// #8 AC1  REQ-LNK-010
void test_failover_table(void) {
    static const struct {
        bool h[3];
        bool usb, wifi, ble;
    } t[] = {
        {{1, 1, 1}, true, false, false},
        {{1, 0, 0}, true, false, false},
        {{0, 1, 0}, true, true, false},
        {{0, 1, 1}, true, true, false},
        /* WiFi policy is true whenever USB is down (REQ-LNK-010); with no association it simply has
         * nothing to send over, which the WiFi task checks separately. The spec table shows "-". */
        {{0, 0, 1}, true, true, true},
        {{0, 0, 0}, true, true, true},
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) {
        TEST_ASSERT_EQUAL(t[i].usb, ems_link_should_send(EMS_LINK_FAILOVER, EMS_LINK_USB, t[i].h));
        TEST_ASSERT_EQUAL(t[i].wifi,
                          ems_link_should_send(EMS_LINK_FAILOVER, EMS_LINK_WIFI, t[i].h));
        TEST_ASSERT_EQUAL(t[i].ble, ems_link_should_send(EMS_LINK_FAILOVER, EMS_LINK_BLE, t[i].h));
    }
}

// #8 AC1; #9 AC4
void test_mode_all(void) {
    for (int m = 0; m < 8; m++) {
        bool h[3] = {(m & 1) != 0, (m & 2) != 0, (m & 4) != 0};
        for (int l = 0; l < 3; l++) {
            TEST_ASSERT_TRUE(ems_link_should_send(EMS_LINK_ALL, (ems_link_t)l, h));
        }
    }
}

// #8 AC8
void test_backoff(void) {
    uint32_t b = 0;
    static const uint32_t want[] = {1000, 2000, 4000, 8000, 16000, 30000, 30000};
    for (int i = 0; i < 7; i++) {
        b = ems_backoff_next_ms(b);
        TEST_ASSERT_EQUAL_UINT32(want[i], b);
    }
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_failover_table);
    RUN_TEST(test_mode_all);
    RUN_TEST(test_backoff);
    return UNITY_END();
}
