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
#include "unity.h"

void setUp(void) {
}
void tearDown(void) {
}

static ems_debounce_t mk(void) {
    ems_debounce_t d = {.n_required = 3};
    return d;
}

// #7 AC1  REQ-DSC-001
void test_first_state_after_n_samples(void) {
    ems_debounce_t d = mk();
    TEST_ASSERT_FALSE(ems_debounce_feed(&d, 1));
    TEST_ASSERT_FALSE(ems_debounce_feed(&d, 1));
    TEST_ASSERT_TRUE(ems_debounce_feed(&d, 1));
    TEST_ASSERT_TRUE(d.valid);
    TEST_ASSERT_EQUAL(1, d.stable);
    TEST_ASSERT_FALSE(ems_debounce_feed(&d, 1)); /* no repeat events */
}

// #7 AC4
void test_chatter_every_sample_gives_no_change(void) {
    ems_debounce_t d = mk();
    for (int i = 0; i < 3; i++) {
        ems_debounce_feed(&d, 1);
    }
    int events = 0;
    for (int i = 0; i < 50; i++) {
        events += ems_debounce_feed(&d, 0);
        events += ems_debounce_feed(&d, 1);
    }
    TEST_ASSERT_EQUAL(0, events);
    TEST_ASSERT_EQUAL(1, d.stable);
}

// #7 AC1 AC4: 60 ms (3 samples at 20 ms) gives exactly one change
void test_held_level_gives_one_event(void) {
    ems_debounce_t d = mk();
    for (int i = 0; i < 3; i++) {
        ems_debounce_feed(&d, 1);
    }
    int events = 0;
    for (int i = 0; i < 10; i++) {
        events += ems_debounce_feed(&d, 0);
    }
    TEST_ASSERT_EQUAL(1, events);
    TEST_ASSERT_EQUAL(0, d.stable);
}

// #7 AC2
void test_active_low_mapping(void) {
    TEST_ASSERT_EQUAL(1, ems_disc_logical(0, true));
    TEST_ASSERT_EQUAL(0, ems_disc_logical(1, true));
    TEST_ASSERT_EQUAL(1, ems_disc_logical(1, false));
    TEST_ASSERT_EQUAL(0, ems_disc_logical(0, false));
}

// #7 AC3  REQ-DSC-002
void test_resend_scheduler(void) {
    TEST_ASSERT_TRUE(ems_disc_should_publish(true, 10, 10, 5000));
    TEST_ASSERT_FALSE(ems_disc_should_publish(false, 4999, 0, 5000));
    TEST_ASSERT_TRUE(ems_disc_should_publish(false, 5000, 0, 5000));
    TEST_ASSERT_TRUE(ems_disc_should_publish(false, 4900, 0xFFFFFF00u, 5000)); /* clock wrap */
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_first_state_after_n_samples);
    RUN_TEST(test_chatter_every_sample_gives_no_change);
    RUN_TEST(test_held_level_gives_one_event);
    RUN_TEST(test_active_low_mapping);
    RUN_TEST(test_resend_scheduler);
    return UNITY_END();
}
