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

#include "ems_alert.h"
#include "unity.h"

void setUp(void) {
}
void tearDown(void) {
}

/* Fake POST: records bodies, answers from a script. */
typedef struct {
    char body[16][160];
    int n;
    int status;  /* answer status */
    bool has_id; /* answer carries an Id */
    int next_id;
    bool transport_fail;
} fp_t;

static ems_err_t fake_post(void *ctx, const char *json, int *status, int *id, bool *has_id) {
    fp_t *f = ctx;
    if (f->n < 16) {
        (void)snprintf(f->body[f->n], sizeof f->body[0], "%s", json);
    }
    f->n++;
    if (f->transport_fail) {
        return EMS_ERR_BUS;
    }
    *status = f->status;
    *has_id = f->has_id && f->status == 200;
    if (*has_id) {
        *id = f->next_id++;
    }
    return EMS_OK;
}

static fp_t F;
static ems_alert_tracker_t T;

static void init(int threshold) {
    memset(&F, 0, sizeof F);
    F.status = 200;
    F.has_id = true;
    F.next_id = 7;
    ems_alert_init(&T, threshold, fake_post, &F);
}

// #8 AC4  REQ-ALR-001
void test_url_derivation(void) {
    char url[128];
    ems_alert_tracker_t t;
    TEST_ASSERT_TRUE(
        ems_alert_setup(&t, "", "http://localhost/setEMS", 3, fake_post, &F, url, sizeof url));
    TEST_ASSERT_EQUAL_STRING("http://localhost/alert", url);
    TEST_ASSERT_TRUE(ems_alert_setup(&t, "", "http://10.0.0.1:8080/setEMS?x=1#f", 3, fake_post, &F,
                                     url, sizeof url));
    TEST_ASSERT_EQUAL_STRING("http://10.0.0.1:8080/alert", url);
    TEST_ASSERT_TRUE(ems_alert_setup(&t, "http://rb01/custom", "http://x/setEMS", 3, fake_post, &F,
                                     url, sizeof url));
    TEST_ASSERT_EQUAL_STRING("http://rb01/custom", url);
    TEST_ASSERT_FALSE(ems_alert_setup(&t, "", "", 3, fake_post, &F, url, sizeof url));
    TEST_ASSERT_FALSE(ems_alert_setup(&t, "", "not a url", 3, fake_post, &F, url, sizeof url));
    TEST_ASSERT_FALSE(
        ems_alert_setup(&t, "", "http://localhost/setEMS", 0, fake_post, &F, url, sizeof url));
    TEST_ASSERT_FALSE(
        ems_alert_setup(&t, "", "http://localhost/setEMS", -1, fake_post, &F, url, sizeof url));
}

// #8 AC4  REQ-ALR-003 REQ-ALR-004 REQ-ALR-005
void test_raise_and_end(void) {
    init(3);
    for (int i = 0; i < 3; i++) {
        ems_alert_failure(&T, 1, "cht1", "CHT 1");
    }
    TEST_ASSERT_EQUAL(1, F.n);
    TEST_ASSERT_EQUAL_STRING("{\"Type\":13,\"Title\":\"CHT 1 probe failure\",\"Active\":true}",
                             F.body[0]);
    ems_alert_failure(&T, 1, "cht1", "CHT 1");
    ems_alert_failure(&T, 1, "cht1", "CHT 1");
    TEST_ASSERT_EQUAL(1, F.n); /* no keep-alive */
    ems_alert_success(&T, 1, "cht1");
    TEST_ASSERT_EQUAL(2, F.n);
    TEST_ASSERT_EQUAL_STRING("{\"Id\":7,\"Active\":false}", F.body[1]);
    ems_alert_success(&T, 1, "cht1");
    TEST_ASSERT_EQUAL(2, F.n);
}

// #8 AC4
void test_intermittent_never_raised(void) {
    init(3);
    for (int i = 0; i < 5; i++) {
        ems_alert_failure(&T, 0, "a", "A");
        ems_alert_failure(&T, 0, "a", "A");
        ems_alert_success(&T, 0, "a");
    }
    TEST_ASSERT_EQUAL(0, F.n);
}

// #8 AC4
void test_title_defaults_to_name_and_is_escaped(void) {
    init(1);
    ems_alert_failure(&T, 2, "oil", "");
    TEST_ASSERT_EQUAL_STRING("{\"Type\":13,\"Title\":\"oil probe failure\",\"Active\":true}",
                             F.body[0]);
    init(1);
    ems_alert_failure(&T, 2, "oil", "O\"il\\");
    TEST_ASSERT_NOT_NULL(strstr(F.body[0], "O\\\"il\\\\ probe failure"));
}

// #8 AC4
void test_independent_probes(void) {
    init(1);
    ems_alert_failure(&T, 0, "a", "a");
    ems_alert_failure(&T, 1, "b", "b");
    TEST_ASSERT_EQUAL(2, F.n);
    ems_alert_success(&T, 0, "a");
    TEST_ASSERT_EQUAL(3, F.n);
    TEST_ASSERT_EQUAL_STRING("{\"Id\":7,\"Active\":false}", F.body[2]);
    TEST_ASSERT_TRUE(T.probe[1].open);
    TEST_ASSERT_EQUAL(8, T.probe[1].id);
}

// #8 AC4
void test_raise_500_then_retry(void) {
    init(2);
    F.status = 500;
    ems_alert_failure(&T, 0, "a", "a");
    ems_alert_failure(&T, 0, "a", "a");
    TEST_ASSERT_FALSE(T.probe[0].open);
    TEST_ASSERT_EQUAL(1, F.n);
    F.status = 200;
    ems_alert_failure(&T, 0, "a", "a"); /* retried on the next failure */
    TEST_ASSERT_TRUE(T.probe[0].open);
    TEST_ASSERT_EQUAL(2, F.n);
}

// #8 AC4
void test_raise_200_without_id_retried(void) {
    init(1);
    F.has_id = false;
    ems_alert_failure(&T, 0, "a", "a");
    TEST_ASSERT_FALSE(T.probe[0].open);
    F.has_id = true;
    ems_alert_failure(&T, 0, "a", "a");
    TEST_ASSERT_TRUE(T.probe[0].open);
    TEST_ASSERT_EQUAL(2, F.n);
}

// #8 AC4
void test_end_500_stays_open_then_404_closes(void) {
    init(1);
    ems_alert_failure(&T, 0, "a", "a");
    F.status = 500;
    ems_alert_success(&T, 0, "a");
    TEST_ASSERT_TRUE(T.probe[0].open);
    F.status = 404;
    ems_alert_success(&T, 0, "a");
    TEST_ASSERT_FALSE(T.probe[0].open);
    TEST_ASSERT_EQUAL(0, T.probe[0].id);
}

// #8 AC4
void test_transport_error_changes_nothing(void) {
    init(1);
    F.transport_fail = true;
    ems_alert_failure(&T, 0, "a", "a");
    TEST_ASSERT_FALSE(T.probe[0].open);
    F.transport_fail = false;
    ems_alert_failure(&T, 0, "a", "a");
    TEST_ASSERT_TRUE(T.probe[0].open);
    F.transport_fail = true;
    ems_alert_success(&T, 0, "a");
    TEST_ASSERT_TRUE(T.probe[0].open);
}

// #8 AC4
void test_disabled_never_posts(void) {
    init(0);
    for (int i = 0; i < 10; i++) {
        ems_alert_failure(&T, 0, "a", "a");
    }
    ems_alert_success(&T, 0, "a");
    ems_alert_end_all(&T);
    TEST_ASSERT_EQUAL(0, F.n);
    init(-1);
    ems_alert_failure(&T, 0, "a", "a");
    TEST_ASSERT_EQUAL(0, F.n);
}

// #8 AC5
void test_end_all_open_alerts(void) {
    init(1);
    ems_alert_failure(&T, 0, "a", "a");
    ems_alert_failure(&T, 5, "b", "b");
    ems_alert_failure(&T, 9, "c", "c");
    int before = F.n;
    ems_alert_end_all(&T);
    TEST_ASSERT_EQUAL(before + 3, F.n);
    TEST_ASSERT_FALSE(T.probe[0].open);
    TEST_ASSERT_FALSE(T.probe[5].open);
    TEST_ASSERT_FALSE(T.probe[9].open);
    /* one attempt each: a failing end stays open and is not retried by end_all itself */
    init(1);
    ems_alert_failure(&T, 0, "a", "a");
    F.status = 500;
    int n0 = F.n;
    ems_alert_end_all(&T);
    TEST_ASSERT_EQUAL(n0 + 1, F.n);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_url_derivation);
    RUN_TEST(test_raise_and_end);
    RUN_TEST(test_intermittent_never_raised);
    RUN_TEST(test_title_defaults_to_name_and_is_escaped);
    RUN_TEST(test_independent_probes);
    RUN_TEST(test_raise_500_then_retry);
    RUN_TEST(test_raise_200_without_id_retried);
    RUN_TEST(test_end_500_stays_open_then_404_closes);
    RUN_TEST(test_transport_error_changes_nothing);
    RUN_TEST(test_disabled_never_posts);
    RUN_TEST(test_end_all_open_alerts);
    return UNITY_END();
}
