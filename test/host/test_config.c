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

#include "ems_config.h"
#include "unity.h"

void setUp(void) {
}
void tearDown(void) {
}

static char *slurp(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL(f);
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)n + 1);
    TEST_ASSERT_EQUAL((size_t)n, fread(b, 1, (size_t)n, f));
    b[n] = '\0';
    fclose(f);
    *len = (size_t)n;
    return b;
}

static ems_err_t parse(const char *json, ems_config_t *c, char *err, size_t en) {
    return ems_config_parse(json, strlen(json), c, err, en);
}

/* Minimal valid config with every pin field substitutable. */
static void build(char *buf, size_t n, int sclk, int mosi, int miso, int sda, int scl, int cs,
                  int rpm, int disc) {
    (void)snprintf(buf, n,
                   "{\"spi\":[{\"dev\":\"spi2\",\"sclk\":%d,\"mosi\":%d,\"miso\":%d}],"
                   "\"i2c\":[{\"dev\":\"i2c0\",\"sda\":%d,\"scl\":%d}],"
                   "\"thermocouples\":[{\"ch\":0,\"name\":\"egt1\",\"dev\":\"spi2\",\"gpio\":%d,"
                   "\"kind\":\"MAX31856K\",\"r0\":1.0}],"
                   "\"adc\":[{\"ch\":16,\"name\":\"oilp\",\"kind\":\"ADS1115\",\"dev\":\"i2c0\","
                   "\"channel\":0,\"r0\":1.0}],"
                   "\"rpm\":{\"ch\":32,\"name\":\"enginerpm\",\"kind\":\"pcnt\",\"gpio\":%d},"
                   "\"discretes\":[{\"ch\":40,\"name\":\"gear\",\"kind\":\"GPIO\",\"gpio\":%d}]}",
                   sclk, mosi, miso, sda, scl, cs, rpm, disc);
}

// #1 AC3  REQ-CFG-100
void test_shipped_config_parses(void) {
    size_t len;
    char *j = slurp(EMS_SHIPPED_CONFIG, &len);
    static ems_config_t c;
    char err[128];
    TEST_ASSERT_EQUAL_MESSAGE(EMS_OK, ems_config_parse(j, len, &c, err, sizeof err), err);
    free(j);
    TEST_ASSERT_EQUAL(12, c.n_tc);
    int en = 0;
    for (int i = 0; i < c.n_tc; i++) {
        en += c.tc[i].id.enabled ? 1 : 0;
    }
    TEST_ASSERT_EQUAL(9, en);
    TEST_ASSERT_EQUAL(2, c.n_adc);
    TEST_ASSERT_TRUE(c.rpm.present);
    TEST_ASSERT_EQUAL(3, c.n_disc);
    TEST_ASSERT_EQUAL(0, c.warnings);
    TEST_ASSERT_EQUAL_STRING("egt1", c.tc[0].id.name);
    TEST_ASSERT_EQUAL_UINT8(0x03, c.tc[0].tc_type);
    TEST_ASSERT_EQUAL(EMS_TC_MAX31856, c.tc[0].chip);
    TEST_ASSERT_EQUAL(2, c.spi[0].dev);
    TEST_ASSERT_EQUAL(3, c.spi[1].dev);
    TEST_ASSERT_TRUE(c.disc[0].active_low);
    TEST_ASSERT_FALSE(c.rpm.edge_rising);
}

// #1 AC4  REQ-CFG-002
void test_forbidden_pins_rejected_on_every_field(void) {
    static const int bad[] = {0, 3, 19, 20, 26, 27, 28, 29, 30, 31, 32, 33, 34, 43, 44, 45, 46};
    static const char *const field[] = {"spi[0].sclk", "spi[0].mosi",      "spi[0].miso",
                                        "i2c[0].sda",  "i2c[0].scl",       "thermocouples[0].gpio",
                                        "rpm.gpio",    "discretes[0].gpio"};
    char buf[1024], err[128], want[64];
    static ems_config_t c;
    /* baseline is valid */
    build(buf, sizeof buf, 12, 11, 13, 8, 9, 10, 15, 16);
    TEST_ASSERT_EQUAL(EMS_OK, parse(buf, &c, err, sizeof err));
    for (size_t b = 0; b < sizeof bad / sizeof bad[0]; b++) {
        for (int f = 0; f < 8; f++) {
            int p[8] = {12, 11, 13, 8, 9, 10, 15, 16};
            p[f] = bad[b];
            build(buf, sizeof buf, p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7]);
            ems_err_t e = parse(buf, &c, err, sizeof err);
            (void)snprintf(want, sizeof want, "%s=%d forbidden", field[f], bad[b]);
            TEST_ASSERT_EQUAL_MESSAGE(EMS_ERR_CONFIG, e, want);
            TEST_ASSERT_NOT_NULL_MESSAGE(strstr(err, want), err);
        }
    }
}

// #1 AC5  REQ-CFG-003
void test_duplicate_gpio_rejected(void) {
    char buf[1024], err[128];
    static ems_config_t c;
    build(buf, sizeof buf, 12, 11, 13, 8, 9, 10, 10, 16); /* CS == RPM pin */
    TEST_ASSERT_EQUAL(EMS_ERR_CONFIG, parse(buf, &c, err, sizeof err));
    TEST_ASSERT_NOT_NULL(strstr(err, "rpm.gpio=10 duplicate"));
    build(buf, sizeof buf, 12, 11, 13, 8, 9, 10, 15, 8); /* discrete == SDA */
    TEST_ASSERT_EQUAL(EMS_ERR_CONFIG, parse(buf, &c, err, sizeof err));
    TEST_ASSERT_NOT_NULL(strstr(err, "duplicate"));
}

// #1 AC5  REQ-CFG-004
void test_duplicate_ch_and_name_rejected(void) {
    char buf[1024], err[128];
    static ems_config_t c;
    build(buf, sizeof buf, 12, 11, 13, 8, 9, 10, 15, 16);
    char *p = strstr(buf, "\"ch\":16");
    p[5] = '0';
    p[6] = ' '; /* ch 0 again (adc vs tc) */
    TEST_ASSERT_EQUAL(EMS_ERR_CONFIG, parse(buf, &c, err, sizeof err));
    TEST_ASSERT_NOT_NULL(strstr(err, "duplicate ch"));
    build(buf, sizeof buf, 12, 11, 13, 8, 9, 10, 15, 16);
    p = strstr(buf, "oilp");
    memcpy(p, "egt1", 4);
    TEST_ASSERT_EQUAL(EMS_ERR_CONFIG, parse(buf, &c, err, sizeof err));
    TEST_ASSERT_NOT_NULL(strstr(err, "duplicate name"));
}

// #1 AC6  REQ-CFG-006
void test_missing_r0_rejected(void) {
    char buf[1024], err[128];
    static ems_config_t c;
    build(buf, sizeof buf, 12, 11, 13, 8, 9, 10, 15, 16);
    char *p = strstr(buf, "\"r0\":1.0}],\"adc\"");
    memcpy(p, "\"rX\":1.0", 8);
    TEST_ASSERT_EQUAL(EMS_ERR_CONFIG, parse(buf, &c, err, sizeof err));
    TEST_ASSERT_EQUAL_STRING("thermocouples[0].r0: required", err);
    build(buf, sizeof buf, 12, 11, 13, 8, 9, 10, 15, 16);
    p = strstr(buf, "\"r0\":1.0}],\"rpm\"");
    memcpy(p, "\"rX\":1.0", 8);
    TEST_ASSERT_EQUAL(EMS_ERR_CONFIG, parse(buf, &c, err, sizeof err));
    TEST_ASSERT_EQUAL_STRING("adc[0].r0: required", err);
}

// #1 AC7  REQ-CFG-008
void test_invalid_json_leaves_output_untouched(void) {
    static ems_config_t c, ref;
    char err[128];
    memset(&c, 0x5A, sizeof c);
    memset(&ref, 0x5A, sizeof ref);
    TEST_ASSERT_EQUAL(EMS_ERR_CONFIG, parse("{\"spi\":[", &c, err, sizeof err));
    TEST_ASSERT_EQUAL(0, memcmp(&c, &ref, sizeof c));
    TEST_ASSERT_EQUAL(EMS_ERR_CONFIG, parse("", &c, err, sizeof err));
    TEST_ASSERT_EQUAL(EMS_ERR_CONFIG, parse("[1]", &c, err, sizeof err));
    /* semantic failure after some sections parsed: still untouched */
    char buf[1024];
    build(buf, sizeof buf, 12, 11, 13, 8, 9, 10, 19, 16);
    TEST_ASSERT_EQUAL(EMS_ERR_CONFIG, parse(buf, &c, err, sizeof err));
    TEST_ASSERT_EQUAL(0, memcmp(&c, &ref, sizeof c));
    /* embedded-fallback decision: a bad file, then the shipped default */
    size_t len;
    char *j = slurp(EMS_SHIPPED_CONFIG, &len);
    bool cfg_err = false;
    if (ems_config_parse("{bad", 4, &c, err, sizeof err) != EMS_OK) {
        cfg_err = true;
        TEST_ASSERT_EQUAL(EMS_OK, ems_config_parse(j, len, &c, err, sizeof err));
    }
    free(j);
    TEST_ASSERT_TRUE(cfg_err);
    TEST_ASSERT_EQUAL(12, c.n_tc);
}

// #1 REQ-CFG-101
void test_defaults_applied(void) {
    static ems_config_t c;
    char err[128];
    const char *j =
        "{\"spi\":[{\"dev\":\"spi2\",\"sclk\":12,\"mosi\":11,\"miso\":13}],"
        "\"i2c\":[{\"dev\":\"i2c0\",\"sda\":8,\"scl\":9}],"
        "\"thermocouples\":[{\"ch\":1,\"name\":\"t1\",\"dev\":\"spi2\",\"gpio\":10,"
        "\"kind\":\"MAX31855\",\"r0\":1}],"
        "\"adc\":[{\"ch\":2,\"name\":\"a1\",\"kind\":\"ADS1115\",\"dev\":\"i2c0\",\"channel\":0,"
        "\"r0\":1}],"
        "\"rpm\":{\"ch\":3,\"name\":\"r\",\"kind\":\"pcnt\",\"gpio\":15},"
        "\"discretes\":[{\"ch\":4,\"name\":\"d\",\"kind\":\"GPIO\",\"gpio\":16}]}";
    TEST_ASSERT_EQUAL_MESSAGE(EMS_OK, parse(j, &c, err, sizeof err), err);
    TEST_ASSERT_EQUAL(6144, c.adc[0].gain_mv);
    TEST_ASSERT_EQUAL(128, c.adc[0].dr_sps);
    TEST_ASSERT_EQUAL(-1, c.adc[0].channel_neg);
    TEST_ASSERT_EQUAL(0x48, c.adc[0].addr);
    TEST_ASSERT_EQUAL_DOUBLE(0.2, c.rpm.alpha);
    TEST_ASSERT_EQUAL(4, c.rpm.ppr);
    TEST_ASSERT_EQUAL(250, c.rpm.window_ms);
    TEST_ASSERT_EQUAL(3, c.disc[0].debounce);
    TEST_ASSERT_EQUAL(5000, c.disc[0].resend_ms);
    TEST_ASSERT_TRUE(c.disc[0].active_low);
    TEST_ASSERT_EQUAL_STRING("t1", c.tc[0].id.title);
    TEST_ASSERT_EQUAL(0, c.tc[0].spi_mode); /* MAX31855 */
    TEST_ASSERT_EQUAL(2000000, c.spi[0].speed_hz);
    TEST_ASSERT_EQUAL(400000, c.i2c[0].speed_hz);
    TEST_ASSERT_EQUAL(5, c.alert_after_failures);
    TEST_ASSERT_EQUAL(4, c.node_id);
    TEST_ASSERT_EQUAL_STRING("http://192.168.10.1/setEMS", c.url);
    TEST_ASSERT_FALSE(c.wifi.enabled);
    TEST_ASSERT_TRUE(c.usb.enabled);
    TEST_ASSERT_EQUAL(2000, c.usb.hb_timeout_ms);
}

// #1 REQ-CFG-101
void test_alpha_clamped(void) {
    static ems_config_t c;
    char err[128], buf[1024];
    build(buf, sizeof buf, 12, 11, 13, 8, 9, 10, 15, 16);
    char *p = strstr(buf, "\"gpio\":15");
    char j2[1200];
    (void)snprintf(j2, sizeof j2, "%.*s\"gpio\":15,\"alpha\":1.5%s", (int)(p - buf), buf, p + 9);
    TEST_ASSERT_EQUAL_MESSAGE(EMS_OK, parse(j2, &c, err, sizeof err), err);
    TEST_ASSERT_EQUAL_DOUBLE(1.0, c.rpm.alpha);
    (void)snprintf(j2, sizeof j2, "%.*s\"gpio\":15,\"alpha\":-1%s", (int)(p - buf), buf, p + 9);
    TEST_ASSERT_EQUAL_MESSAGE(EMS_OK, parse(j2, &c, err, sizeof err), err);
    TEST_ASSERT_EQUAL_DOUBLE(0.0, c.rpm.alpha);
}

// #1 REQ-CFG-001
void test_unknown_field_accepted_with_warning(void) {
    static ems_config_t c;
    char err[128], buf[1024], j2[1200];
    build(buf, sizeof buf, 12, 11, 13, 8, 9, 10, 15, 16);
    (void)snprintf(j2, sizeof j2, "{\"future\":1,%s", buf + 1);
    TEST_ASSERT_EQUAL_MESSAGE(EMS_OK, parse(j2, &c, err, sizeof err), err);
    TEST_ASSERT_EQUAL(1, c.warnings);
}

// #1 REQ-CFG-007
void test_max31856_needs_mosi(void) {
    static ems_config_t c;
    char err[128], buf[1024];
    build(buf, sizeof buf, 12, -1, 13, 8, 9, 10, 15, 16);
    TEST_ASSERT_EQUAL(EMS_ERR_CONFIG, parse(buf, &c, err, sizeof err));
    TEST_ASSERT_NOT_NULL(strstr(err, "mosi"));
    /* MAX31855 only: mosi -1 is fine */
    char *p = strstr(buf, "MAX31856K");
    memcpy(p, "MAX31855 ", 9);
    p = strstr(buf, "MAX31855 ");
    char j2[1100];
    (void)snprintf(j2, sizeof j2, "%.*sMAX31855%s", (int)(p - buf), buf, p + 9);
    TEST_ASSERT_EQUAL_MESSAGE(EMS_OK, parse(j2, &c, err, sizeof err), err);
}

// #1 REQ-CFG-005
void test_enum_errors(void) {
    static ems_config_t c;
    char err[128], buf[1024], j2[1200];
    build(buf, sizeof buf, 12, 11, 13, 8, 9, 10, 15, 16);
    char *p = strstr(buf, "\"channel\":0");
    (void)snprintf(j2, sizeof j2, "%.*s\"channel\":0,\"gain_mv\":3000%s", (int)(p - buf), buf,
                   p + 11);
    TEST_ASSERT_EQUAL(EMS_ERR_CONFIG, parse(j2, &c, err, sizeof err));
    TEST_ASSERT_EQUAL_STRING("adc[0].gain_mv: 3000 not in {6144,4096,2048,1024,512,256}", err);
    (void)snprintf(j2, sizeof j2, "%.*s\"channel\":1,\"channel_neg\":2%s", (int)(p - buf), buf,
                   p + 11);
    TEST_ASSERT_EQUAL(EMS_ERR_CONFIG, parse(j2, &c, err, sizeof err));
    TEST_ASSERT_NOT_NULL(strstr(err, "pair 1-2"));
    (void)snprintf(j2, sizeof j2, "%.*s\"channel\":2,\"channel_neg\":3%s", (int)(p - buf), buf,
                   p + 11);
    TEST_ASSERT_EQUAL_MESSAGE(EMS_OK, parse(j2, &c, err, sizeof err), err);
    TEST_ASSERT_EQUAL(3, c.adc[0].channel_neg);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_shipped_config_parses);
    RUN_TEST(test_forbidden_pins_rejected_on_every_field);
    RUN_TEST(test_duplicate_gpio_rejected);
    RUN_TEST(test_duplicate_ch_and_name_rejected);
    RUN_TEST(test_missing_r0_rejected);
    RUN_TEST(test_invalid_json_leaves_output_untouched);
    RUN_TEST(test_defaults_applied);
    RUN_TEST(test_alpha_clamped);
    RUN_TEST(test_unknown_field_accepted_with_warning);
    RUN_TEST(test_max31856_needs_mosi);
    RUN_TEST(test_enum_errors);
    return UNITY_END();
}
