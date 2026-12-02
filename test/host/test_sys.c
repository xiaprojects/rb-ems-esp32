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
#include "ems_led.h"
#include "ems_sys.h"
#include "unity.h"

void setUp(void) {
}
void tearDown(void) {
}

// #10 AC1  REQ-SYS-001
void test_image_validation_decision(void) {
    TEST_ASSERT_TRUE(ems_sys_image_ok(0x3F, 0x3F, false));
    TEST_ASSERT_TRUE(ems_sys_image_ok(0xFF, 0x3F, false));  /* extra bits are fine */
    TEST_ASSERT_FALSE(ems_sys_image_ok(0x3B, 0x3F, false)); /* one task never fed */
    TEST_ASSERT_FALSE(ems_sys_image_ok(0x3F, 0x3F, true));  /* cfgErr */
    TEST_ASSERT_FALSE(ems_sys_image_ok(0x00, 0x00, false)); /* no tasks at all is not healthy */
}

// #10 REQ-SYS-003
void test_wdt_reset_classes(void) {
    TEST_ASSERT_FALSE(ems_sys_reset_is_wdt(0));
    for (int c = 1; c <= 4; c++) {
        TEST_ASSERT_TRUE(ems_sys_reset_is_wdt(c));
    }
    TEST_ASSERT_FALSE(ems_sys_reset_is_wdt(5));
}

// #10 AC4  truth table: (any_healthy, cfg_err, any_fault)
void test_led_pattern_truth_table(void) {
    for (int m = 0; m < 8; m++) {
        bool h = (m & 1) != 0, c = (m & 2) != 0, f = (m & 4) != 0;
        ems_led_pattern_t want = c    ? EMS_LED_SOLID
                                 : !h ? EMS_LED_FAST
                                 : f  ? EMS_LED_DOUBLE
                                      : EMS_LED_SLOW;
        TEST_ASSERT_EQUAL(want, ems_led_pattern(h, c, f));
    }
}

// #10 AC4  waveforms over one second (10 ticks of 100 ms)
void test_led_waveforms(void) {
    static const char *const want[] = {"1111100000", "1010101010", "1111111111", "1010000000"};
    static const ems_led_pattern_t p[] = {EMS_LED_SLOW, EMS_LED_FAST, EMS_LED_SOLID,
                                          EMS_LED_DOUBLE};
    for (int i = 0; i < 4; i++) {
        char got[11];
        for (uint32_t t = 0; t < 10; t++) {
            got[t] = ems_led_level(p[i], t) ? '1' : '0';
        }
        got[10] = '\0';
        TEST_ASSERT_EQUAL_STRING(want[i], got);
    }
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_image_validation_decision);
    RUN_TEST(test_wdt_reset_classes);
    RUN_TEST(test_led_pattern_truth_table);
    RUN_TEST(test_led_waveforms);
    return UNITY_END();
}
