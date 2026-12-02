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
#include "ems_rpm.h"
#include "unity.h"

void setUp(void) {
}
void tearDown(void) {
}

// #5 AC1 AC2  REQ-RPM-001
void test_raw_and_ema(void) {
    ems_rpm_t r = {.ppr = 4, .window_ms = 50, .alpha = 0.2};
    double raw = -1;
    TEST_ASSERT_EQUAL(3000, ems_rpm_update(&r, 10, &raw));
    TEST_ASSERT_EQUAL_DOUBLE(3000.0, raw);
    TEST_ASSERT_EQUAL(2400, ems_rpm_update(&r, 0, &raw));
    TEST_ASSERT_EQUAL_DOUBLE(0.0, raw);
}

// #5 AC3
void test_alpha_extremes_and_clamp(void) {
    ems_rpm_t r = {.ppr = 1, .window_ms = 20, .alpha = 1.0};
    double raw;
    TEST_ASSERT_EQUAL(3000, ems_rpm_update(&r, 1, &raw));
    TEST_ASSERT_EQUAL(0, ems_rpm_update(&r, 0, &raw));
    ems_rpm_t z = {.ppr = 1, .window_ms = 20, .alpha = 0.0};
    TEST_ASSERT_EQUAL(3000, ems_rpm_update(&z, 1, &raw));
    TEST_ASSERT_EQUAL(3000, ems_rpm_update(&z, 0, &raw));
    ems_rpm_t hi = {.ppr = 1, .window_ms = 20, .alpha = 1.7};
    ems_rpm_update(&hi, 1, &raw);
    TEST_ASSERT_EQUAL(0, ems_rpm_update(&hi, 0, &raw)); /* clamped to 1 */
    ems_rpm_t lo = {.ppr = 1, .window_ms = 20, .alpha = -0.3};
    ems_rpm_update(&lo, 1, &raw);
    TEST_ASSERT_EQUAL(3000, ems_rpm_update(&lo, 0, &raw)); /* clamped to 0 */
}

// #5 AC4
void test_counter_wrap(void) {
    TEST_ASSERT_EQUAL_UINT32(32, ems_rpm_pulse_delta(0x00000010, (int32_t)0xFFFFFFF0u));
    TEST_ASSERT_EQUAL_UINT32(5, ems_rpm_pulse_delta(105, 100));
    TEST_ASSERT_EQUAL_UINT32(0, ems_rpm_pulse_delta(-7, -7));
}

// #5 AC6
void test_send_rule_sequence(void) {
    ems_rpm_send_t s = {.min_delta = 5, .max_gap_ms = 3000};
    static const int in[] = {1000, 1002, 1004, 1005, 1001, 2000, 0};
    static const int want[] = {1000, 1005, 2000, 0};
    int got[7], n = 0;
    for (uint32_t i = 0; i < 7; i++) {
        if (ems_rpm_should_send(&s, in[i], i)) {
            got[n++] = in[i];
            ems_rpm_mark_sent(&s, in[i], i);
        }
    }
    TEST_ASSERT_EQUAL(4, n);
    TEST_ASSERT_EQUAL_INT_ARRAY(want, got, 4);
}

// #5 AC6
void test_send_rule_max_gap(void) {
    ems_rpm_send_t s = {.min_delta = 5, .max_gap_ms = 3000};
    uint32_t t0 = 10000;
    TEST_ASSERT_TRUE(ems_rpm_should_send(&s, 2400, t0));
    ems_rpm_mark_sent(&s, 2400, t0);
    TEST_ASSERT_FALSE(ems_rpm_should_send(&s, 2401, t0 + 10));
    TEST_ASSERT_TRUE(ems_rpm_should_send(&s, 2402, t0 + 3000));
}

// #5 AC6: a failed send is not marked, so the same value is offered again
void test_failed_send_not_marked(void) {
    ems_rpm_send_t s = {.min_delta = 5, .max_gap_ms = 3000};
    ems_rpm_mark_sent(&s, 1000, 0);
    TEST_ASSERT_TRUE(ems_rpm_should_send(&s, 1500, 10));
    TEST_ASSERT_TRUE(ems_rpm_should_send(&s, 1500, 20));
}

// #5 REQ-RPM-005
void test_sanity_limit(void) {
    ems_rpm_t r = {.ppr = 4, .window_ms = 250, .alpha = 0.2};
    uint32_t max = ems_rpm_max_pulses(&r); /* 20000 RPM = 333.3 pulses per 250 ms at ppr 4 */
    TEST_ASSERT_EQUAL_UINT32(333, max);
    uint32_t p25000 = 417; /* 25000 RPM */
    TEST_ASSERT_TRUE(p25000 > max);
    uint32_t p2400 = 40; /* 2400 RPM */
    TEST_ASSERT_FALSE(p2400 > max);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_raw_and_ema);
    RUN_TEST(test_alpha_extremes_and_clamp);
    RUN_TEST(test_counter_wrap);
    RUN_TEST(test_send_rule_sequence);
    RUN_TEST(test_send_rule_max_gap);
    RUN_TEST(test_failed_send_not_marked);
    RUN_TEST(test_sanity_limit);
    return UNITY_END();
}
