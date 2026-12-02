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
#include <stdio.h>
#include <string.h>

#include "ems_crc.h"
#include "ems_proto.h"
#include "unity.h"

void setUp(void) {
}
void tearDown(void) {
}

#define IT(c, n, v, t, s) {.name = n, .value = v, .vt = t, .st = s, .ch = c}

// #3 AC2  REQ-USB-001..004
void test_golden_data_lines(void) {
    ems_proto_item_t shuffled[] = {IT(32, "enginerpm", 2450, EMS_VT_INT, EMS_ST_OK),
                                   IT(0, "egt1", 712.5f, EMS_VT_FLOAT, EMS_ST_OK),
                                   IT(2, "egt3", 0, EMS_VT_FLOAT, EMS_ST_FAULT)};
    char b[256];
    int n = ems_proto_data_line(b, sizeof b, 'd', 0, 1000, shuffled, 3);
    TEST_ASSERT_GREATER_THAN(0, n);
    TEST_ASSERT_EQUAL_STRING("{\"k\":\"d\",\"v\":1,\"seq\":0,\"t\":1000,\"d\":{\"egt1\":712.500,"
                             "\"enginerpm\":2450},\"f\":[\"egt3\"]}*5378\n",
                             b);
    TEST_ASSERT_EQUAL((int)strlen(b), n);

    n = ems_proto_data_line(b, sizeof b, 'd', 65535, 0, NULL, 0);
    TEST_ASSERT_EQUAL_STRING("{\"k\":\"d\",\"v\":1,\"seq\":65535,\"t\":0,\"d\":{},\"f\":[]}*798D\n",
                             b);

    ems_proto_item_t snap[] = {IT(0, "egt1", 712.5f, EMS_VT_FLOAT, EMS_ST_OK),
                               IT(2, "egt3", 0, EMS_VT_FLOAT, EMS_ST_FAULT),
                               IT(40, "gearnose", 1, EMS_VT_INT, EMS_ST_OK)};
    n = ems_proto_data_line(b, sizeof b, 's', 1, 2000, snap, 3);
    TEST_ASSERT_EQUAL_STRING("{\"k\":\"s\",\"v\":1,\"seq\":1,\"t\":2000,\"d\":{\"egt1\":712.500,"
                             "\"gearnose\":1},\"f\":[\"egt3\"]}*B785\n",
                             b);
}

// #3 AC2  REQ-USB-005
void test_golden_heartbeat(void) {
    ems_hb_info_t hb = {
        .node = 4, .fw = "0.1.0+abc1234", .up_s = 12, .drop = 0, .rst = "poweron", .wdt = 0};
    char b[256];
    int n = ems_proto_hb_line(b, sizeof b, &hb);
    TEST_ASSERT_GREATER_THAN(0, n);
    TEST_ASSERT_EQUAL_STRING("{\"k\":\"hb\",\"v\":1,\"node\":4,\"fw\":\"0.1.0+abc1234\",\"up\":12,"
                             "\"wifi\":false,\"ble\":false,\"cfgErr\":false,\"drop\":0,"
                             "\"rst\":\"poweron\",\"wdt\":0}*419E\n",
                             b);
}

// #3 AC2  REQ-USB-002
void test_nan_and_not_configured_and_overflow(void) {
    ems_proto_item_t it[] = {
        IT(0, "a", NAN, EMS_VT_FLOAT, EMS_ST_OK), IT(1, "b", INFINITY, EMS_VT_INT, EMS_ST_OK),
        IT(2, "c", 1.0f, EMS_VT_FLOAT, EMS_ST_NOT_CONFIGURED),
        IT(3, "d", -0.5f, EMS_VT_FLOAT, EMS_ST_OK), IT(4, "e", 2.6f, EMS_VT_INT, EMS_ST_OK)};
    char b[256];
    TEST_ASSERT_GREATER_THAN(0, ems_proto_data_line(b, sizeof b, 'd', 3, 5, it, 5));
    TEST_ASSERT_NOT_NULL(strstr(b, "\"d\":{\"d\":-0.500,\"e\":3},\"f\":[\"a\",\"b\"]}*"));
    TEST_ASSERT_EQUAL(-1, ems_proto_data_line(b, 20, 'd', 3, 5, it, 5));
}

static void mk(char *out, size_t n, const char *json) {
    (void)snprintf(out, n, "%s*%04X", json,
                   (unsigned)ems_crc16_ccitt_false((const uint8_t *)json, strlen(json)));
}

// #3 AC6  REQ-USB-010
void test_host_parser(void) {
    ems_host_msg_t m;
    const char *ok = "{\"k\":\"hb\",\"v\":1}*4B8E";
    TEST_ASSERT_EQUAL(EMS_OK, ems_proto_parse_host_line(ok, strlen(ok), &m));
    TEST_ASSERT_EQUAL(EMS_HOST_HB, m.kind);
    const char *bad = "{\"k\":\"hb\",\"v\":1}*4B8F";
    TEST_ASSERT_EQUAL(EMS_ERR_CRC, ems_proto_parse_host_line(bad, strlen(bad), &m));
    char b[128];
    mk(b, sizeof b, "{\"k\":\"hb\",\"v\":2}");
    TEST_ASSERT_EQUAL(EMS_ERR_VERSION, ems_proto_parse_host_line(b, strlen(b), &m));
    mk(b, sizeof b, "{\"k\":\"xx\",\"v\":1}");
    TEST_ASSERT_EQUAL(EMS_ERR_UNKNOWN, ems_proto_parse_host_line(b, strlen(b), &m));
    mk(b, sizeof b, "garbage");
    TEST_ASSERT_EQUAL(EMS_ERR_PARSE, ems_proto_parse_host_line(b, strlen(b), &m));
    TEST_ASSERT_EQUAL(EMS_ERR_CRC, ems_proto_parse_host_line("garbage", 7, &m));
    TEST_ASSERT_EQUAL(EMS_ERR_CRC, ems_proto_parse_host_line("", 0, &m));
    const char *cr = "{\"k\":\"hb\",\"v\":1}*4B8E\r";
    TEST_ASSERT_EQUAL(EMS_OK, ems_proto_parse_host_line(cr, strlen(cr), &m));
    const char *lc = "{\"k\":\"hb\",\"v\":1}*4b8e";
    TEST_ASSERT_EQUAL(EMS_OK, ems_proto_parse_host_line(lc, strlen(lc), &m));
    mk(b, sizeof b, "{\"k\":\"hb\"}");
    TEST_ASSERT_EQUAL(EMS_ERR_PARSE, ems_proto_parse_host_line(b, strlen(b), &m));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_golden_data_lines);
    RUN_TEST(test_golden_heartbeat);
    RUN_TEST(test_nan_and_not_configured_and_overflow);
    RUN_TEST(test_host_parser);
    return UNITY_END();
}
