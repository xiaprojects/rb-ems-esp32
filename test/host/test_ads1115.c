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

#include "ems_adc_cycle.h"
#include "ems_ads1115.h"
#include "fake_i2c.h"
#include "unity.h"

void setUp(void) {
}
void tearDown(void) {
}

typedef struct {
    fake_i2c_t i2c;
    fake_clock_t clk;
    ems_clock_t k;
    ems_i2c_bus_t bus;
} env_t;

static void env_init(env_t *e) {
    memset(e, 0, sizeof *e);
    e->k = fake_clock(&e->clk);
    e->bus = (ems_i2c_bus_t){.xfer = fake_i2c_xfer, .ctx = &e->i2c, .clk = &e->k};
    e->i2c.chip[0].present = true;
    e->i2c.chip[1].present = true;
}

// #4 AC1  REQ-ADC-001
void test_gain_table(void) {
    static const struct {
        int mv;
        uint16_t bits;
        double lsb;
    } t[] = {{6144, 0x0000, 187.5e-6}, {4096, 0x0200, 125e-6},   {2048, 0x0400, 62.5e-6},
             {1024, 0x0600, 31.25e-6}, {512, 0x0800, 15.625e-6}, {256, 0x0A00, 7.8125e-6}};
    for (size_t i = 0; i < 6; i++) {
        uint16_t b;
        double l;
        TEST_ASSERT_EQUAL(EMS_OK, ems_ads1115_gain(t[i].mv, &b, &l));
        TEST_ASSERT_EQUAL_HEX16(t[i].bits, b);
        TEST_ASSERT_EQUAL_DOUBLE(t[i].lsb, l);
    }
    static const int bad[] = {0, 5000, 128, -1};
    for (size_t i = 0; i < 4; i++) {
        uint16_t b;
        double l;
        TEST_ASSERT_EQUAL(EMS_ERR_ARG, ems_ads1115_gain(bad[i], &b, &l));
    }
}

// #4 AC1  REQ-ADC-001
void test_rate_table(void) {
    static const struct {
        int sps;
        uint16_t bits;
        uint32_t conv;
    } t[] = {{8, 0x0000, 125}, {16, 0x0020, 63}, {32, 0x0040, 32}, {64, 0x0060, 16},
             {128, 0x0080, 8}, {250, 0x00A0, 4}, {475, 0x00C0, 3}, {860, 0x00E0, 2}};
    for (size_t i = 0; i < 8; i++) {
        uint16_t b;
        uint32_t c;
        TEST_ASSERT_EQUAL(EMS_OK, ems_ads1115_rate(t[i].sps, &b, &c));
        TEST_ASSERT_EQUAL_HEX16(t[i].bits, b);
        TEST_ASSERT_EQUAL_UINT32(t[i].conv, c);
        TEST_ASSERT_GREATER_OR_EQUAL_INT(1000 / t[i].sps - 1, (int)c);
    }
    static const int bad[] = {0, 100, 1000};
    for (size_t i = 0; i < 3; i++) {
        uint16_t b;
        uint32_t c;
        TEST_ASSERT_EQUAL(EMS_ERR_ARG, ems_ads1115_rate(bad[i], &b, &c));
    }
}

// #4 AC2
void test_mux_table(void) {
    uint16_t b;
    static const uint16_t se[] = {0x4000, 0x5000, 0x6000, 0x7000};
    for (int i = 0; i < 4; i++) {
        TEST_ASSERT_EQUAL(EMS_OK, ems_ads1115_mux(i, -1, &b));
        TEST_ASSERT_EQUAL_HEX16(se[i], b);
    }
    TEST_ASSERT_EQUAL(EMS_ERR_ARG, ems_ads1115_mux(-2, -1, &b));
    TEST_ASSERT_EQUAL(EMS_ERR_ARG, ems_ads1115_mux(4, -1, &b));
    static const int ok[][3] = {{0, 1, 0x0000}, {0, 3, 0x1000}, {1, 3, 0x2000}, {2, 3, 0x3000}};
    for (int i = 0; i < 4; i++) {
        TEST_ASSERT_EQUAL(EMS_OK, ems_ads1115_mux(ok[i][0], ok[i][1], &b));
        TEST_ASSERT_EQUAL_HEX16(ok[i][2], b);
    }
    static const int bad[][2] = {{1, 0}, {0, 2}, {1, 2}, {3, 2}, {0, 0}};
    for (int i = 0; i < 5; i++) {
        TEST_ASSERT_EQUAL(EMS_ERR_ARG, ems_ads1115_mux(bad[i][0], bad[i][1], &b));
    }
}

// #4 AC3 AC6  REQ-ADC-002 REQ-ADC-003
void test_read_vectors(void) {
    static const struct {
        uint8_t addr;
        int ch, neg, gain, sps;
        bool clamp;
        int16_t raw;
        uint16_t cfg;
        double volts;
    } v[] = {
        {0x48, 0, -1, 4096, 860, true, 0x7FFF, 0xC3E3, 32767 * 125e-6},
        {0x48, 3, -1, 512, 475, true, 16384, 0xF9C3, 0.256},
        {0x48, 1, -1, 6144, 860, true, -10, 0xD1E3, 0.0},
        {0x48, 1, -1, 6144, 860, false, -16, 0xD1E3, -16 * 187.5e-6},
        {0x49, 0, 1, 2048, 860, false, -32768, 0x85E3, -2.048},
        {0x49, 2, 3, 256, 860, false, 100, 0xBBE3, 100 * 7.8125e-6},
    };
    for (size_t i = 0; i < sizeof v / sizeof v[0]; i++) {
        env_t e;
        env_init(&e);
        e.i2c.chip[v[i].addr - 0x48].conv = v[i].raw;
        ems_ads1115_opts_t o = {.addr = v[i].addr,
                                .channel = v[i].ch,
                                .channel_neg = v[i].neg,
                                .gain_mv = v[i].gain,
                                .dr_sps = v[i].sps,
                                .clamp0 = v[i].clamp};
        double volts = 99;
        TEST_ASSERT_EQUAL(EMS_OK, ems_ads1115_read(&e.bus, &o, &volts));
        TEST_ASSERT_EQUAL_HEX16(v[i].cfg, e.i2c.chip[v[i].addr - 0x48].cfg);
        TEST_ASSERT_EQUAL_DOUBLE(v[i].volts, volts);
    }
}

// #4 AC5  REQ-ADC-002
void test_timeout_and_bus_errors(void) {
    env_t e;
    env_init(&e);
    e.i2c.chip[0].os_never = true;
    ems_ads1115_opts_t o = {.addr = 0x48,
                            .channel = 0,
                            .channel_neg = -1,
                            .gain_mv = 4096,
                            .dr_sps = 128,
                            .clamp0 = true};
    double v;
    TEST_ASSERT_EQUAL(EMS_ERR_TIMEOUT, ems_ads1115_read(&e.bus, &o, &v));
    /* conv 8 ms: wait 18, then at most 2*8+50 = 66 ms of polling (+ one 10 ms step) */
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(18 + 66 + 10, e.clk.total_delay);

    env_init(&e);
    e.i2c.fail = true;
    TEST_ASSERT_EQUAL(EMS_ERR_BUS, ems_ads1115_read(&e.bus, &o, &v));
    env_init(&e);
    o.addr = 0x4A; /* nobody there: NACK */
    TEST_ASSERT_EQUAL(EMS_ERR_BUS, ems_ads1115_read(&e.bus, &o, &v));
}

// #4 AC4
void test_invalid_options_no_traffic(void) {
    env_t e;
    env_init(&e);
    ems_ads1115_opts_t bad[] = {
        {.addr = 0x48, .channel = 4, .channel_neg = -1, .gain_mv = 4096, .dr_sps = 128},
        {.addr = 0x48, .channel = 1, .channel_neg = 2, .gain_mv = 4096, .dr_sps = 128},
        {.addr = 0x48, .channel = 0, .channel_neg = -1, .gain_mv = 3000, .dr_sps = 128},
        {.addr = 0x48, .channel = 0, .channel_neg = -1, .gain_mv = 4096, .dr_sps = 100},
    };
    for (int i = 0; i < 4; i++) {
        double v;
        TEST_ASSERT_EQUAL(EMS_ERR_ARG, ems_ads1115_read(&e.bus, &bad[i], &v));
    }
    TEST_ASSERT_EQUAL(0, e.i2c.writes);
    TEST_ASSERT_EQUAL(0, e.i2c.total_xfers);
}

typedef struct {
    uint8_t ch[16];
    float v[16];
    ems_status_t st[16];
    int n;
} pub_t;

static void pub(void *ctx, uint8_t ch, float v, ems_status_t st) {
    pub_t *p = ctx;
    p->ch[p->n] = ch;
    p->v[p->n] = v;
    p->st[p->n] = st;
    p->n++;
}

static ems_adc_channel_t mkch(uint8_t ch, uint8_t addr, int c) {
    ems_adc_channel_t a = {.enabled = true,
                           .ch = ch,
                           .opts = {.addr = addr,
                                    .channel = c,
                                    .channel_neg = -1,
                                    .gain_mv = 4096,
                                    .dr_sps = 128,
                                    .clamp0 = true},
                           .r0 = 1.0,
                           .r0_offset = 0.0,
                           .vt = EMS_VT_FLOAT};
    return a;
}

// #4 AC7  REQ-ADC-005 (filter) and scaling
void test_scale_filter_and_int(void) {
    env_t e;
    env_init(&e);
    ems_adc_channel_t c[1] = {mkch(1, 0x48, 0)};
    c[0].r0 = 1.0;
    c[0].average_level = 50;
    ems_adc_cycle_t cy = {.chans = c, .n = 1, .bus = e.bus};
    pub_t p = {0};
    /* 10.0 then 61.0 after r0 = 80 (the codes of 10 V and 61 V do not fit in 16 bits) */
    c[0].r0 = 80.0; /* 0.125 V * 80 = 10 */
    e.i2c.chip[0].conv = 1000;
    ems_adc_cycle_run(&cy, pub, &p);
    TEST_ASSERT_EQUAL_FLOAT(10.0f, p.v[0]);
    e.i2c.chip[0].conv = 6100; /* 0.7625 V * 80 = 61.0 */
    e.i2c.fail = true;         /* a failed read does not move the state */
    ems_adc_cycle_run(&cy, pub, &p);
    TEST_ASSERT_EQUAL(EMS_ST_FAULT, p.st[1]);
    e.i2c.fail = false;
    ems_adc_cycle_run(&cy, pub, &p);
    TEST_ASSERT_EQUAL_FLOAT((10.0f * 50.0f + 61.0f) / 51.0f, p.v[2]);
    TEST_ASSERT_EQUAL_FLOAT(11.0f, p.v[2]);

    /* level 0: passthrough, and the int conversion truncates toward zero */
    ems_avg_t f = {0};
    TEST_ASSERT_EQUAL_FLOAT(7.5f, ems_avg_apply(&f, 0, 7.5f));
    TEST_ASSERT_FALSE(f.init);
    c[0].average_level = 0;
    c[0].vt = EMS_VT_INT;
    c[0].r0 = 4.0;
    c[0].r0_offset = 0.0;
    e.i2c.chip[0].conv = 23800; /* 2.975 V x 4 = 11.9 */
    p.n = 0;
    ems_adc_cycle_run(&cy, pub, &p);
    TEST_ASSERT_EQUAL_FLOAT(11.0f, p.v[0]);
    c[0].opts.channel_neg = 1; /* differential: signed */
    c[0].opts.channel = 0;
    c[0].opts.clamp0 = false;
    e.i2c.chip[0].conv = -23800;
    p.n = 0;
    ems_adc_cycle_run(&cy, pub, &p);
    TEST_ASSERT_EQUAL_FLOAT(-11.0f, p.v[0]);
    /* scale r0/r0Offset */
    c[0].vt = EMS_VT_FLOAT;
    c[0].r0 = 2.0;
    c[0].r0_offset = 1.0;
    e.i2c.chip[0].conv = 8000; /* 1.0 V */
    p.n = 0;
    ems_adc_cycle_run(&cy, pub, &p);
    TEST_ASSERT_EQUAL_FLOAT(3.0f, p.v[0]);
}

// #4 AC8  REQ-ADC-006
void test_chip_absent_isolation(void) {
    env_t e;
    env_init(&e);
    e.i2c.chip[1].present = false; /* 0x49 absent */
    e.i2c.chip[0].conv = 8000;
    ems_adc_channel_t c[4] = {mkch(18, 0x48, 2), mkch(19, 0x48, 3), mkch(20, 0x49, 0),
                              mkch(21, 0x49, 1)};
    ems_adc_cycle_t cy = {.chans = c, .n = 4, .bus = e.bus};
    pub_t p = {0};
    ems_adc_cycle_run(&cy, pub, &p);
    TEST_ASSERT_EQUAL(4, p.n);
    TEST_ASSERT_EQUAL(EMS_ST_OK, p.st[0]);
    TEST_ASSERT_EQUAL(EMS_ST_OK, p.st[1]);
    TEST_ASSERT_EQUAL(EMS_ST_FAULT, p.st[2]);
    TEST_ASSERT_EQUAL(EMS_ST_FAULT, p.st[3]);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, p.v[0]);
    /* 3 x 50 ms gaps between 4 channels */
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(150, e.clk.total_delay);
}

// #4 REQ-ADC-006: stretched period
void test_min_period(void) {
    env_t e;
    env_init(&e);
    ems_adc_channel_t c[8];
    for (int i = 0; i < 8; i++) {
        c[i] = mkch((uint8_t)(16 + i), 0x48, i % 4);
        c[i].opts.dr_sps = 8;
    }
    ems_adc_cycle_t cy = {.chans = c, .n = 8, .bus = e.bus};
    uint32_t p = ems_adc_cycle_min_period_ms(&cy);
    TEST_ASSERT_GREATER_THAN_UINT32(1000, p);
    TEST_ASSERT_LESS_THAN_UINT32(1600, p);
    c[0].enabled = false;
    TEST_ASSERT_LESS_THAN_UINT32(p, ems_adc_cycle_min_period_ms(&cy));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_gain_table);
    RUN_TEST(test_rate_table);
    RUN_TEST(test_mux_table);
    RUN_TEST(test_read_vectors);
    RUN_TEST(test_timeout_and_bus_errors);
    RUN_TEST(test_invalid_options_no_traffic);
    RUN_TEST(test_scale_filter_and_int);
    RUN_TEST(test_chip_absent_isolation);
    RUN_TEST(test_min_period);
    return UNITY_END();
}
