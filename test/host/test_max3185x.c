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

#include "ems_decode.h"
#include "ems_max3185x.h"
#include "fake_spi.h"
#include "unity.h"

void setUp(void) {
}
void tearDown(void) {
}

// #2 AC1  REQ-TC-001  (MAX31855 datasheet table)
void test_max31855_vectors(void) {
    static const struct {
        uint32_t tc14, i12;
        double tc, in;
    } v[] = {
        {0x1900, 0x000, 1600.0, 0},   {0x0FA0, 0x000, 1000.0, 0}, {0x0193, 0x000, 100.75, 0},
        {0x0064, 0x000, 25.0, 0},     {0x0000, 0x000, 0.0, 0},    {0x3FFF, 0x000, -0.25, 0},
        {0x3FFC, 0x000, -1.0, 0},     {0x3C18, 0x000, -250.0, 0}, {0x0000, 0x7F0, 0, 127.0},
        {0x0000, 0x649, 0, 100.5625}, {0x0000, 0x190, 0, 25.0},   {0x0000, 0xFFF, 0, -0.0625},
        {0x0000, 0xFF0, 0, -1.0},     {0x0000, 0xEC0, 0, -20.0},  {0x0000, 0xC90, 0, -55.0},
    };
    for (size_t i = 0; i < sizeof v / sizeof v[0]; i++) {
        max31855_result_t r = ems_decode_max31855(frame31855(v[i].tc14, v[i].i12));
        TEST_ASSERT_FALSE(r.fault);
        TEST_ASSERT_EQUAL_DOUBLE(v[i].tc, r.tc_c);
        TEST_ASSERT_EQUAL_DOUBLE(v[i].in, r.internal_c);
    }
}

// #2 AC2  REQ-TC-001
void test_max31855_faults(void) {
    static const struct {
        uint32_t bits;
        const char *text;
    } v[] = {{0x1, "FAULT (Open Circuit)"},
             {0x2, "FAULT (Short to GND)"},
             {0x4, "FAULT (Short to VCC)"},
             {0x0, "FAULT"},
             {0x7, "FAULT (Short to VCC) (Short to GND) (Open Circuit)"}};
    for (size_t i = 0; i < sizeof v / sizeof v[0]; i++) {
        uint32_t raw = frame31855(0x0064, 0x190) | 0x00010000u | v[i].bits;
        max31855_result_t r = ems_decode_max31855(raw);
        char t[64];
        ems_max31855_status_text(&r, t, sizeof t);
        TEST_ASSERT_EQUAL_STRING(v[i].text, t);
        TEST_ASSERT_EQUAL_DOUBLE(-500.0, r.tc_c);
        fake_spi_t f = {.frame31855 = raw};
        ems_spi_dev_t d = fake_spi_dev(&f);
        double temp = 1;
        TEST_ASSERT_EQUAL(EMS_ERR_FAULT, ems_max31855_read(&d, &temp));
    }
}

// #2 AC3  REQ-TC-002  (MAX31856 datasheet)
void test_max31856_ltc_vectors(void) {
    static const struct {
        uint32_t raw;
        double c;
    } v[] = {{0x640000, 1600},   {0x3E8000, 1000},      {0x064F00, 100.9375},   {0x019000, 25},
             {0x000100, 0.0625}, {0x000020, 0.0078125}, {0xFFFFE0, -0.0078125}, {0xFFFC00, -0.25},
             {0xFFF000, -1},     {0xF06000, -250}};
    for (size_t i = 0; i < sizeof v / sizeof v[0]; i++) {
        uint8_t b[3] = {(uint8_t)(v[i].raw >> 16), (uint8_t)(v[i].raw >> 8), (uint8_t)v[i].raw};
        TEST_ASSERT_EQUAL_DOUBLE(v[i].c, ems_decode_max31856_ltc(b));
    }
}

// #2 AC4  REQ-TC-012
void test_max31856_init_framing(void) {
    fake_spi_t f = {.is31856 = true};
    f.regs[1] = 0x03;
    ems_spi_dev_t d = fake_spi_dev(&f);
    TEST_ASSERT_EQUAL(EMS_OK, ems_max31856_init(&d, EMS_MAX31856_TYPE_T));
    TEST_ASSERT_EQUAL(3, f.n);
    TEST_ASSERT_EQUAL_HEX8(0x80, f.log[0].tx[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80, f.log[0].tx[1]);
    TEST_ASSERT_EQUAL_HEX8(0x01, f.log[1].tx[0]);
    TEST_ASSERT_EQUAL_HEX8(0x81, f.log[2].tx[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80, f.regs[0]);
    TEST_ASSERT_EQUAL_HEX8(0x07, f.regs[1]);

    fake_spi_t g = {.is31856 = true};
    g.regs[1] = 0x43;
    d = fake_spi_dev(&g);
    TEST_ASSERT_EQUAL(EMS_OK, ems_max31856_init(&d, EMS_MAX31856_TYPE_K));
    TEST_ASSERT_EQUAL_HEX8(0x43, g.regs[1]); /* high nibble kept */
}

// #2 AC5  REQ-TC-013
void test_max31856_cycle_framing_and_reinit(void) {
    fake_spi_t f = {.is31856 = true};
    ems_spi_dev_t d = fake_spi_dev(&f);
    TEST_ASSERT_EQUAL(EMS_OK, ems_max31856_init(&d, EMS_MAX31856_TYPE_K));
    fake_set_ltc(&f, 0x064F00);
    f.n = 0;
    double t = 0;
    bool re = true;
    TEST_ASSERT_EQUAL(EMS_OK, ems_max31856_read(&d, EMS_MAX31856_TYPE_K, &t, &re));
    TEST_ASSERT_FALSE(re);
    TEST_ASSERT_EQUAL_DOUBLE(100.9375, t);
    TEST_ASSERT_EQUAL(2, f.n);
    TEST_ASSERT_EQUAL_HEX8(0x00, f.log[0].tx[0]);
    TEST_ASSERT_EQUAL(3, f.log[0].len);
    TEST_ASSERT_EQUAL_HEX8(0x0C, f.log[1].tx[0]);
    TEST_ASSERT_EQUAL(4, f.log[1].len);

    f.regs[0] = 0x00; /* chip lost its configuration */
    f.n = 0;
    TEST_ASSERT_EQUAL(EMS_ERR_FAULT, ems_max31856_read(&d, EMS_MAX31856_TYPE_K, &t, &re));
    TEST_ASSERT_TRUE(re);
    TEST_ASSERT_EQUAL(4, f.n); /* readback + 3 init transactions */
    TEST_ASSERT_EQUAL_HEX8(0x80, f.log[1].tx[0]);
    TEST_ASSERT_EQUAL(EMS_OK, ems_max31856_read(&d, EMS_MAX31856_TYPE_K, &t, &re));
    TEST_ASSERT_FALSE(re);
    /* wrong type nibble also re-initialises */
    f.regs[1] = 0x07;
    TEST_ASSERT_EQUAL(EMS_ERR_FAULT, ems_max31856_read(&d, EMS_MAX31856_TYPE_K, &t, &re));
    TEST_ASSERT_TRUE(re);
}

// #2 AC6  REQ-TC-010 REQ-TC-013
void test_no_response_and_bus_errors(void) {
    fake_spi_t a = {.frame31855 = 0x00000000};
    ems_spi_dev_t d = fake_spi_dev(&a);
    double t;
    TEST_ASSERT_EQUAL(EMS_ERR_NO_RESPONSE, ems_max31855_read(&d, &t));
    a.frame31855 = 0xFFFFFFFFu;
    TEST_ASSERT_EQUAL(EMS_ERR_NO_RESPONSE, ems_max31855_read(&d, &t));
    a.fail = true;
    TEST_ASSERT_EQUAL(EMS_ERR_BUS, ems_max31855_read(&d, &t));

    fake_spi_t f = {.is31856 = true};
    d = fake_spi_dev(&f);
    bool re;
    ems_max31856_init(&d, EMS_MAX31856_TYPE_K);
    fake_set_ltc(&f, 0x000000);
    TEST_ASSERT_EQUAL(EMS_ERR_NO_RESPONSE, ems_max31856_read(&d, EMS_MAX31856_TYPE_K, &t, &re));
    fake_set_ltc(&f, 0x7FFFFF);
    TEST_ASSERT_EQUAL(EMS_ERR_NO_RESPONSE, ems_max31856_read(&d, EMS_MAX31856_TYPE_K, &t, &re));
    f.fail = true;
    TEST_ASSERT_EQUAL(EMS_ERR_BUS, ems_max31856_read(&d, EMS_MAX31856_TYPE_K, &t, &re));
}

typedef struct {
    char seq[16];
    int n;
    bool fail;
} cs_rec_t;

static void cs_set(void *c, int level) {
    cs_rec_t *r = c;
    r->seq[r->n++] = level ? 'H' : 'L';
}
static ems_err_t cs_xfer(void *c, const uint8_t *tx, uint8_t *rx, size_t len) {
    cs_rec_t *r = c;
    (void)tx;
    (void)rx;
    (void)len;
    r->seq[r->n++] = 'X';
    return r->fail ? EMS_ERR_BUS : EMS_OK;
}

// #2 AC7  REQ-TC-014
void test_cs_sequence(void) {
    cs_rec_t r = {0};
    TEST_ASSERT_EQUAL(EMS_OK, ems_spi_cs_xfer(cs_set, &r, cs_xfer, &r, NULL, NULL, 4));
    r.seq[r.n] = '\0';
    TEST_ASSERT_EQUAL_STRING("HLXH", r.seq);
    cs_rec_t g = {.fail = true};
    TEST_ASSERT_EQUAL(EMS_ERR_BUS, ems_spi_cs_xfer(cs_set, &g, cs_xfer, &g, NULL, NULL, 4));
    g.seq[g.n] = '\0';
    TEST_ASSERT_EQUAL_STRING("HLXH", g.seq);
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

typedef struct {
    fake_spi_t spi[6];
    ems_tc_sensor_t s[6];
    fake_clock_t clk;
    ems_clock_t k;
} bank_t;

static void make_bank(bank_t *b, bool use31855) {
    memset(b, 0, sizeof *b);
    b->k = fake_clock(&b->clk);
    for (int i = 0; i < 6; i++) {
        b->spi[i].is31856 = !use31855;
        b->spi[i].frame31855 = frame31855(0x0193, 0x190); /* 100.75 */
        b->spi[i].regs[0] = 0x80;
        b->spi[i].regs[1] = 0x03;
        fake_set_ltc(&b->spi[i], 0x64C00); /* 100.75 */
        b->s[i] = (ems_tc_sensor_t){.chip = use31855 ? EMS_TC_MAX31855 : EMS_TC_MAX31856,
                                    .tc_type = 0x03,
                                    .ch = (uint8_t)i,
                                    .enabled = true,
                                    .r0 = 1.0,
                                    .r0_offset = 0,
                                    .dev = fake_spi_dev(&b->spi[i])};
    }
}

// #2 AC8 AC9  REQ-TC-020
void test_bank_cycle_isolation_and_scaling(void) {
    for (int kind = 0; kind < 2; kind++) {
        bank_t b;
        make_bank(&b, kind == 1);
        b.s[1].r0 = 0.93;
        b.s[1].r0_offset = 1.0;
        b.spi[3].fail = true;
        b.s[5].enabled = false;
        ems_tc_bank_t bank = {.sensors = b.s, .n = 6, .clk = &b.k};
        pub_t p = {0};
        ems_tc_bank_cycle(&bank, pub, &p);
        TEST_ASSERT_EQUAL(5, p.n);
        for (int i = 0; i < 5; i++) {
            TEST_ASSERT_EQUAL_UINT8(i, p.ch[i]);
        }
        TEST_ASSERT_EQUAL(EMS_ST_FAULT, p.st[3]);
        TEST_ASSERT_EQUAL(EMS_ST_OK, p.st[0]);
        TEST_ASSERT_EQUAL(EMS_ST_OK, p.st[4]);
        TEST_ASSERT_EQUAL_FLOAT(100.75f, p.v[0]);
        TEST_ASSERT_EQUAL_FLOAT(94.6975f, p.v[1]);
        TEST_ASSERT_EQUAL(0, b.spi[5].n); /* disabled: never read */
        TEST_ASSERT_EQUAL_UINT32(4 * 20, b.clk.total_delay);
    }
}

// #2 REQ-TC-021
void test_bank_init_only_enabled_max31856(void) {
    bank_t b;
    make_bank(&b, false);
    b.s[2].enabled = false;
    b.s[4].chip = EMS_TC_MAX31855;
    ems_tc_bank_t bank = {.sensors = b.s, .n = 6, .clk = &b.k};
    ems_tc_bank_init(&bank);
    TEST_ASSERT_EQUAL(3, b.spi[0].n);
    TEST_ASSERT_EQUAL(0, b.spi[2].n);
    TEST_ASSERT_EQUAL(0, b.spi[4].n);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_max31855_vectors);
    RUN_TEST(test_max31855_faults);
    RUN_TEST(test_max31856_ltc_vectors);
    RUN_TEST(test_max31856_init_framing);
    RUN_TEST(test_max31856_cycle_framing_and_reinit);
    RUN_TEST(test_no_response_and_bus_errors);
    RUN_TEST(test_cs_sequence);
    RUN_TEST(test_bank_cycle_isolation_and_scaling);
    RUN_TEST(test_bank_init_only_enabled_max31856);
    return UNITY_END();
}
