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
#include "ems_max3185x.h"
#include "ems_proto.h"
#include "ems_store_core.h"
#include "fake_spi.h"
#include "unity.h"

void setUp(void) {
}
void tearDown(void) {
}

typedef struct {
    uint8_t ch[16];
    ems_status_t st[16];
    int n;
} pub_t;

static void pub(void *ctx, uint8_t ch, float v, ems_status_t st) {
    (void)v;
    pub_t *p = ctx;
    p->ch[p->n] = ch;
    p->st[p->n] = st;
    p->n++;
}

typedef struct {
    fake_spi_t spi[6];
    ems_tc_sensor_t s[6];
    fake_clock_t clk;
    ems_clock_t k;
} bank_t;

static void make_bank(bank_t *b, uint8_t first_ch) {
    memset(b, 0, sizeof *b);
    b->k = fake_clock(&b->clk);
    for (int i = 0; i < 6; i++) {
        b->spi[i].is31856 = true;
        b->spi[i].regs[0] = 0x80;
        b->spi[i].regs[1] = 0x03;
        fake_set_ltc(&b->spi[i], 0x64C00);
        b->s[i] = (ems_tc_sensor_t){.chip = EMS_TC_MAX31856,
                                    .tc_type = 0x03,
                                    .ch = (uint8_t)(first_ch + i),
                                    .enabled = true,
                                    .r0 = 1.0,
                                    .dev = fake_spi_dev(&b->spi[i])};
    }
}

// #6 AC2  REQ-TC-040
void test_bank_b_failure_does_not_touch_bank_a(void) {
    bank_t a, b;
    make_bank(&a, 0);
    make_bank(&b, 6);
    for (int i = 0; i < 6; i++) {
        b.spi[i].fail = true;
    }
    ems_tc_bank_t ba = {.sensors = a.s, .n = 6, .clk = &a.k};
    ems_tc_bank_t bb = {.sensors = b.s, .n = 6, .clk = &b.k};
    pub_t pa = {0}, pb = {0};
    ems_tc_bank_cycle(&bb, pub, &pb);
    ems_tc_bank_cycle(&ba, pub, &pa);
    TEST_ASSERT_EQUAL(6, pa.n);
    TEST_ASSERT_EQUAL(6, pb.n);
    for (int i = 0; i < 6; i++) {
        TEST_ASSERT_EQUAL(EMS_ST_OK, pa.st[i]);
        TEST_ASSERT_EQUAL(EMS_ST_FAULT, pb.st[i]);
    }
}

/* A fake whose every transfer takes the worst case time and then fails. */
typedef struct {
    fake_clock_t *clk;
    uint32_t xfer_ms;
} slow_t;

static ems_err_t slow_xfer(void *ctx, const uint8_t *tx, uint8_t *rx, size_t len) {
    (void)tx;
    (void)rx;
    (void)len;
    slow_t *s = ctx;
    s->clk->now += s->xfer_ms;
    return EMS_ERR_BUS;
}

// #6 AC3
void test_failing_bank_cycle_is_bounded(void) {
    fake_clock_t clk = {0};
    ems_clock_t k = fake_clock(&clk);
    slow_t slow = {.clk = &clk, .xfer_ms = 100}; /* REQ-GEN-005: driver call <= 100 ms */
    ems_tc_sensor_t s[6];
    for (int i = 0; i < 6; i++) {
        s[i] = (ems_tc_sensor_t){.chip = EMS_TC_MAX31856,
                                 .tc_type = 3,
                                 .ch = (uint8_t)i,
                                 .enabled = true,
                                 .r0 = 1.0,
                                 .dev = {.xfer = slow_xfer, .ctx = &slow}};
    }
    ems_tc_bank_t b = {.sensors = s, .n = 6, .clk = &k};
    pub_t p = {0};
    ems_tc_bank_cycle(&b, pub, &p);
    TEST_ASSERT_EQUAL(6, p.n);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(6 * (100 + 20), clk.now);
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

// #6 AC4  REQ-TC-042
void test_disabled_spares_are_not_configured_and_not_sent(void) {
    size_t len;
    char *j = slurp(EMS_SHIPPED_CONFIG, &len);
    static ems_config_t cfg;
    static ems_store_core_t st;
    char err[128];
    TEST_ASSERT_EQUAL(EMS_OK, ems_config_parse(j, len, &cfg, err, sizeof err));
    free(j);
    ems_store_core_init(&st, &cfg);
    for (int i = 0; i < cfg.n_tc; i++) {
        ems_store_core_publish(&st, cfg.tc[i].id.ch, 100.0f, EMS_ST_OK, 0);
    }
    ems_proto_item_t it[EMS_MAX_CH];
    size_t n = ems_store_core_snapshot(&st, EMS_CONS_USB, 0, it, EMS_MAX_CH);
    /* 9 TC + 2 ADC + RPM + 3 discretes */
    TEST_ASSERT_EQUAL(15, n);
    char line[1100];
    TEST_ASSERT_GREATER_THAN(0, ems_proto_data_line(line, sizeof line, 's', 0, 0, it, n));
    TEST_ASSERT_NULL(strstr(line, "tcspare"));
    /* the enabled bank B probes are in the line (published OK or listed in f) */
    TEST_ASSERT_NOT_NULL(strstr(line, "cht1"));
    TEST_ASSERT_NOT_NULL(strstr(line, "outsidetemperature"));
    /* the two banks use different SPI hosts and disjoint pins */
    TEST_ASSERT_EQUAL(2, cfg.spi[0].dev);
    TEST_ASSERT_EQUAL(3, cfg.spi[1].dev);
    TEST_ASSERT_EQUAL(0, cfg.tc[0].bus);
    TEST_ASSERT_EQUAL(1, cfg.tc[6].bus);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_bank_b_failure_does_not_touch_bank_a);
    RUN_TEST(test_failing_bank_cycle_is_bounded);
    RUN_TEST(test_disabled_spares_are_not_configured_and_not_sent);
    return UNITY_END();
}
