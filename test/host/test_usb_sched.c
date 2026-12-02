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
#include <stdlib.h>
#include <string.h>

#include "ems_crc.h"
#include "ems_usb_sched.h"
#include "unity.h"

void setUp(void) {
}
void tearDown(void) {
}

/* Fake writer: records every write call; can be told to short-write the next call. */
typedef struct {
    char w[256][1100];
    size_t wl[256];
    int n;
    bool short_next;
    bool always_stuck;
} fw_t;

static size_t fake_write(void *ctx, const uint8_t *buf, size_t len) {
    fw_t *f = ctx;
    size_t take = len;
    if (f->always_stuck) {
        take = 0;
    } else if (f->short_next) {
        take = len / 2;
        f->short_next = false;
    }
    if (f->n < 256) {
        memcpy(f->w[f->n], buf, take);
        f->wl[f->n] = take;
        f->w[f->n][take] = '\0';
        f->n++;
    }
    return take;
}

static fw_t F;
static ems_usb_sched_t S;
static const ems_hb_info_t HB = {.node = 4, .fw = "0.1.0+abc1234", .up_s = 1, .rst = "poweron"};

static void init(void) {
    memset(&F, 0, sizeof F);
    ems_usb_sched_init(&S, 2000, fake_write, &F);
}

static bool crc_ok(const char *line, size_t len) {
    const char *star = memchr(line, '*', len);
    const char *last = NULL;
    for (const char *p = line; p < line + len; p++) {
        if (*p == '*') {
            last = p;
        }
    }
    (void)star;
    if (last == NULL || line[len - 1] != '\n' || len - (size_t)(last - line) != 6) {
        return false;
    }
    unsigned got = (unsigned)strtoul(last + 1, NULL, 16);
    return got == ems_crc16_ccitt_false((const uint8_t *)line, (size_t)(last - line));
}

// #3 AC3 AC5  REQ-USB-020
void test_eight_ticks_six_partial_two_snapshots(void) {
    init();
    ems_proto_item_t one = {.name = "egt1", .value = 1, .vt = EMS_VT_FLOAT, .ch = 0};
    ems_proto_item_t all[3] = {{.name = "egt1", .value = 1, .ch = 0},
                               {.name = "egt2", .value = 2, .ch = 1},
                               {.name = "egt3", .value = 3, .ch = 2}};
    int nd = 0, ns = 0, nh = 0;
    for (int t = 0; t < 8; t++) {
        if (ems_usb_sched_next_kind(&S) == 's') {
            ems_usb_sched_tick(&S, (uint32_t)t * 250, all, 3, &HB);
        } else {
            ems_usb_sched_tick(&S, (uint32_t)t * 250, &one, 1, &HB);
        }
    }
    int seq_expect = 0;
    for (int i = 0; i < F.n; i++) {
        if (strncmp(F.w[i], "{\"k\":\"d\"", 8) == 0) {
            nd++;
        } else if (strncmp(F.w[i], "{\"k\":\"s\"", 8) == 0) {
            ns++;
        } else if (strncmp(F.w[i], "{\"k\":\"hb\"", 9) == 0) {
            nh++;
            continue;
        }
        char want[24];
        (void)snprintf(want, sizeof want, "\"seq\":%d,", seq_expect++);
        TEST_ASSERT_NOT_NULL(strstr(F.w[i], want));
        TEST_ASSERT_TRUE(crc_ok(F.w[i], F.wl[i]));
    }
    TEST_ASSERT_EQUAL(6, nd);
    TEST_ASSERT_EQUAL(2, ns);
    TEST_ASSERT_EQUAL(2, nh); /* heartbeat right after each snapshot (REQ-USB-022) */
    TEST_ASSERT_EQUAL(8, seq_expect);
    /* heartbeat follows the snapshot */
    TEST_ASSERT_EQUAL_STRING_LEN("{\"k\":\"s\"", F.w[3], 8);
    TEST_ASSERT_EQUAL_STRING_LEN("{\"k\":\"hb\"", F.w[4], 9);
}

// #3 AC3
void test_no_updates_snapshot_only_every_fourth_tick(void) {
    init();
    ems_proto_item_t all[1] = {{.name = "egt1", .value = 1, .ch = 0}};
    for (int t = 0; t < 8; t++) {
        if (ems_usb_sched_next_kind(&S) == 's') {
            ems_usb_sched_tick(&S, (uint32_t)t * 250, all, 1, &HB);
        } else {
            ems_usb_sched_tick(&S, (uint32_t)t * 250, NULL, 0, &HB);
        }
    }
    int ns = 0;
    for (int i = 0; i < F.n; i++) {
        TEST_ASSERT_NULL(strstr(F.w[i], "{\"k\":\"d\""));
        ns += strncmp(F.w[i], "{\"k\":\"s\"", 8) == 0;
    }
    TEST_ASSERT_EQUAL(2, ns);
}

// #3 AC4  REQ-USB-021
void test_snapshot_split_into_valid_lines(void) {
    init();
    static ems_proto_item_t all[64];
    static char names[64][24];
    for (int i = 0; i < 64; i++) {
        (void)snprintf(names[i], sizeof names[i], "channel_name_long_%04d", i);
        all[i] = (ems_proto_item_t){.name = names[i], .value = 12345.678f, .ch = (uint8_t)i};
    }
    S.tick = 3;
    ems_usb_sched_tick(&S, 1000, all, 64, &HB);
    int lines = 0;
    int found[64] = {0};
    for (int i = 0; i < F.n; i++) {
        if (strncmp(F.w[i], "{\"k\":\"s\"", 8) != 0) {
            continue;
        }
        lines++;
        TEST_ASSERT_LESS_OR_EQUAL(1024, F.wl[i]);
        TEST_ASSERT_TRUE(crc_ok(F.w[i], F.wl[i]));
        for (int c = 0; c < 64; c++) {
            if (strstr(F.w[i], names[c]) != NULL) {
                found[c]++;
            }
        }
    }
    TEST_ASSERT_GREATER_OR_EQUAL(2, lines);
    for (int c = 0; c < 64; c++) {
        TEST_ASSERT_EQUAL_MESSAGE(1, found[c], names[c]);
    }
    TEST_ASSERT_EQUAL_UINT16((uint16_t)lines, S.seq);
}

// #3 AC5
void test_seq_wraps(void) {
    init();
    S.seq = 65535;
    ems_proto_item_t one = {.name = "egt1", .value = 1, .ch = 0};
    ems_usb_sched_tick(&S, 0, &one, 1, &HB);
    ems_usb_sched_tick(&S, 250, &one, 1, &HB);
    TEST_ASSERT_NOT_NULL(strstr(F.w[0], "\"seq\":65535,"));
    TEST_ASSERT_NOT_NULL(strstr(F.w[1], "\"seq\":0,"));
}

// #3 AC8 AC9  REQ-USB-031
void test_short_write_resyncs_with_newline(void) {
    init();
    ems_proto_item_t one = {.name = "egt1", .value = 1, .ch = 0};
    F.short_next = true;
    ems_usb_sched_tick(&S, 0, &one, 1, &HB);
    TEST_ASSERT_EQUAL(1, S.tx_drop);
    ems_usb_sched_tick(&S, 250, &one, 1, &HB);
    TEST_ASSERT_EQUAL_STRING("\n", F.w[1]);
    TEST_ASSERT_EQUAL_STRING_LEN("{\"k\":\"d\"", F.w[2], 8);
    TEST_ASSERT_EQUAL(1, S.tx_drop);
}

// #3 AC8  a host that never reads: nothing blocks, lines are dropped and counted
void test_stuck_host_drops_and_counts(void) {
    init();
    F.always_stuck = true;
    ems_proto_item_t one = {.name = "egt1", .value = 1, .ch = 0};
    for (int i = 0; i < 20; i++) {
        ems_usb_sched_tick(&S, (uint32_t)i * 250, &one, 1, &HB);
    }
    TEST_ASSERT_GREATER_THAN(0, S.tx_drop);
    F.always_stuck = false;
    ems_usb_sched_tick(&S, 5000, &one, 1, &HB);
    TEST_ASSERT_EQUAL_STRING("\n", F.w[F.n - 2]);
}

// #3 AC10  heartbeat carries the reject counter
void test_heartbeat_drop_count(void) {
    init();
    ems_usb_sched_rx(&S, (const uint8_t *)"junk\n", 5, 0);
    S.tick = 3;
    ems_usb_sched_tick(&S, 1000, NULL, 0, &HB);
    TEST_ASSERT_NOT_NULL(strstr(F.w[F.n - 1], "\"drop\":1,"));
}

// #3 AC6 AC7
void test_health_and_rx(void) {
    init();
    const char *hb = "{\"k\":\"hb\",\"v\":1}*4B8E\n";
    TEST_ASSERT_FALSE(ems_usb_sched_healthy(&S, 0, true));
    ems_usb_sched_rx(&S, (const uint8_t *)hb, strlen(hb), 0);
    TEST_ASSERT_TRUE(ems_usb_sched_healthy(&S, 0, true));
    TEST_ASSERT_TRUE(ems_usb_sched_healthy(&S, 2000, true));
    TEST_ASSERT_FALSE(ems_usb_sched_healthy(&S, 2001, true));
    TEST_ASSERT_FALSE(ems_usb_sched_healthy(&S, 1000, false)); /* host disconnected */
    /* bad CRC: dropped, counted, does not refresh */
    const char *bad = "{\"k\":\"hb\",\"v\":1}*4B8F\n";
    ems_usb_sched_rx(&S, (const uint8_t *)bad, strlen(bad), 1500);
    TEST_ASSERT_EQUAL(1, S.drop);
    TEST_ASSERT_FALSE(ems_usb_sched_healthy(&S, 2001, true));
    /* split over several reads, CRLF */
    ems_usb_sched_rx(&S, (const uint8_t *)"{\"k\":\"hb\",", 10, 3000);
    ems_usb_sched_rx(&S, (const uint8_t *)"\"v\":1}*4B8E\r\n", 13, 3000);
    TEST_ASSERT_TRUE(ems_usb_sched_healthy(&S, 3500, true));
    TEST_ASSERT_EQUAL(1, S.drop);
    /* over-long line: one drop, then recovers on the next line */
    char big[400];
    memset(big, 'x', sizeof big);
    ems_usb_sched_rx(&S, (const uint8_t *)big, sizeof big, 4000);
    ems_usb_sched_rx(&S, (const uint8_t *)"\n", 1, 4000);
    TEST_ASSERT_EQUAL(2, S.drop);
    ems_usb_sched_rx(&S, (const uint8_t *)hb, strlen(hb), 4100);
    TEST_ASSERT_EQUAL(2, S.drop);
    TEST_ASSERT_TRUE(ems_usb_sched_healthy(&S, 4100, true));
    /* unknown kind with a valid CRC: dropped */
    ems_usb_sched_rx(&S, (const uint8_t *)"{\"k\":\"xx\",\"v\":1}*", 17, 4200);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_eight_ticks_six_partial_two_snapshots);
    RUN_TEST(test_no_updates_snapshot_only_every_fourth_tick);
    RUN_TEST(test_snapshot_split_into_valid_lines);
    RUN_TEST(test_seq_wraps);
    RUN_TEST(test_short_write_resyncs_with_newline);
    RUN_TEST(test_stuck_host_drops_and_counts);
    RUN_TEST(test_heartbeat_drop_count);
    RUN_TEST(test_health_and_rx);
    return UNITY_END();
}
