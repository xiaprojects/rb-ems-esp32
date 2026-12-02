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
#include <stdio.h>
#include <string.h>

#include "ems_wifi_sched.h"
#include "unity.h"

void setUp(void) {
}
void tearDown(void) {
}

typedef struct {
    char body[32][200];
    int n;
    int status;
    bool fail;
} http_t;

static ems_err_t fake_http(void *ctx, const char *body, int *status) {
    http_t *h = ctx;
    if (h->n < 32) {
        (void)snprintf(h->body[h->n], sizeof h->body[0], "%s", body);
    }
    h->n++;
    if (h->fail) {
        return EMS_ERR_BUS;
    }
    *status = h->status;
    return EMS_OK;
}

static http_t H;
static ems_wifi_sched_t S;

static void init(void) {
    memset(&H, 0, sizeof H);
    H.status = 200;
    ems_wifi_sched_init(&S, fake_http, &H, 32, 5, 3000);
}

// #8 AC2  REQ-ALR / link-protocol section 4
void test_http_payload_golden(void) {
    ems_proto_item_t it[] = {
        {.name = "enginerpm", .value = 2450, .vt = EMS_VT_INT, .st = EMS_ST_OK, .ch = 32},
        {.name = "egt1", .value = 712.5f, .vt = EMS_VT_FLOAT, .st = EMS_ST_OK, .ch = 0},
        {.name = "egt3", .value = 0, .vt = EMS_VT_FLOAT, .st = EMS_ST_FAULT, .ch = 2},
        {.name = "gearnose", .value = 1, .vt = EMS_VT_INT, .st = EMS_ST_OK, .ch = 40}};
    char b[128];
    TEST_ASSERT_GREATER_THAN(0, ems_proto_http_payload(b, sizeof b, it, 4));
    TEST_ASSERT_EQUAL_STRING("{\"egt1\":712.500,\"enginerpm\":2450,\"gearnose\":1}", b);
    TEST_ASSERT_EQUAL(-1, ems_proto_http_payload(b, 10, it, 4));
}

// #8 AC3  RPM on its own, data once per second without RPM
void test_data_per_second_rpm_separately(void) {
    init();
    ems_proto_item_t it[] = {
        {.name = "egt1", .value = 700, .vt = EMS_VT_FLOAT, .st = EMS_ST_OK, .ch = 0},
        {.name = "enginerpm", .value = 2400, .vt = EMS_VT_INT, .st = EMS_ST_OK, .ch = 32}};
    ems_wifi_sched_tick(&S, 0, it, 2);
    TEST_ASSERT_EQUAL(2, H.n);
    TEST_ASSERT_EQUAL_STRING("{\"egt1\":700.000}", H.body[0]);
    TEST_ASSERT_EQUAL_STRING("{\"enginerpm\":2400}", H.body[1]);
    ems_wifi_sched_tick(&S, 250, it, 2); /* RPM unchanged: nothing */
    ems_wifi_sched_tick(&S, 500, it, 2);
    ems_wifi_sched_tick(&S, 750, it, 2);
    TEST_ASSERT_EQUAL(2, H.n);
    ems_wifi_sched_tick(&S, 1000, it, 2);
    TEST_ASSERT_EQUAL(3, H.n);
    it[1].value = 2500;
    ems_wifi_sched_tick(&S, 1250, it, 2);
    TEST_ASSERT_EQUAL(4, H.n);
    TEST_ASSERT_EQUAL_STRING("{\"enginerpm\":2500}", H.body[3]);
}

// #8 test 4: RPM marked sent only on 200
void test_rpm_marked_only_on_200(void) {
    init();
    ems_proto_item_t it[] = {
        {.name = "enginerpm", .value = 1500, .vt = EMS_VT_INT, .st = EMS_ST_OK, .ch = 32}};
    H.status = 500;
    ems_wifi_sched_tick(&S, 0, it, 1);
    TEST_ASSERT_EQUAL(1, H.n);
    TEST_ASSERT_FALSE(S.rpm_send.any);
    TEST_ASSERT_FALSE(ems_wifi_sched_healthy(&S, 0));
    ems_wifi_sched_tick(&S, 250, it, 1); /* offered again */
    TEST_ASSERT_EQUAL(2, H.n);
    H.fail = true;
    ems_wifi_sched_tick(&S, 500, it, 1);
    TEST_ASSERT_FALSE(S.rpm_send.any);
    H.fail = false;
    H.status = 200;
    ems_wifi_sched_tick(&S, 750, it, 1);
    TEST_ASSERT_TRUE(S.rpm_send.any);
    TEST_ASSERT_EQUAL(1500, S.rpm_send.last_sent);
}

// #8 AC7
void test_health_window(void) {
    init();
    ems_proto_item_t it[] = {
        {.name = "egt1", .value = 700, .vt = EMS_VT_FLOAT, .st = EMS_ST_OK, .ch = 0}};
    TEST_ASSERT_FALSE(ems_wifi_sched_healthy(&S, 0));
    ems_wifi_sched_tick(&S, 1000, it, 1);
    TEST_ASSERT_TRUE(ems_wifi_sched_healthy(&S, 1000));
    TEST_ASSERT_TRUE(ems_wifi_sched_healthy(&S, 4000));
    TEST_ASSERT_FALSE(ems_wifi_sched_healthy(&S, 4001));
}

// #8 AC3: FAULT channels and an empty set are not posted
void test_nothing_to_post(void) {
    init();
    ems_proto_item_t it[] = {
        {.name = "egt1", .value = 0, .vt = EMS_VT_FLOAT, .st = EMS_ST_FAULT, .ch = 0}};
    ems_wifi_sched_tick(&S, 0, it, 1);
    TEST_ASSERT_EQUAL(0, H.n);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_http_payload_golden);
    RUN_TEST(test_data_per_second_rpm_separately);
    RUN_TEST(test_rpm_marked_only_on_200);
    RUN_TEST(test_health_window);
    RUN_TEST(test_nothing_to_post);
    return UNITY_END();
}
