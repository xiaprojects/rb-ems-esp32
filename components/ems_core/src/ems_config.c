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
#include "ems_config.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"

typedef struct {
    char *err;
    size_t errlen;
    int warnings;
    bool failed;
    char pin_owner[49][80];
    bool ch_used[EMS_MAX_CH];
    char names[EMS_MAX_CH][24];
    int n_names;
    bool ch_name_used[EMS_MAX_CH];
} pctx_t;

static ems_err_t fail(pctx_t *c, const char *fmt, ...) {
    if (!c->failed) {
        c->failed = true;
        if (c->err != NULL && c->errlen > 0) {
            va_list ap;
            va_start(ap, fmt);
            (void)vsnprintf(c->err, c->errlen, fmt, ap);
            va_end(ap);
        }
    }
    return EMS_ERR_CONFIG;
}

bool ems_config_pin_allowed(int n) {
    return (n == 1 || n == 2 || (n >= 4 && n <= 18) || n == 21 || (n >= 35 && n <= 42) || n == 47 ||
            n == 48);
}

/* ---- typed getters. All return EMS_OK, or EMS_ERR_CONFIG with the message set ---- */

static void mkpath(char *out, size_t n, const char *pfx, const char *key) {
    if (pfx[0] != '\0') {
        (void)snprintf(out, n, "%s.%s", pfx, key);
    } else {
        (void)snprintf(out, n, "%s", key);
    }
}

static ems_err_t get_num(pctx_t *c, const cJSON *o, const char *pfx, const char *key, bool required,
                         double *out) {
    char p[80];
    mkpath(p, sizeof p, pfx, key);
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(o, key);
    if (it == NULL || cJSON_IsNull(it)) {
        return required ? fail(c, "%s: required", p) : EMS_OK;
    }
    if (!cJSON_IsNumber(it) || !isfinite(it->valuedouble)) {
        return fail(c, "%s: must be a number", p);
    }
    *out = it->valuedouble;
    return EMS_OK;
}

static bool has(const cJSON *o, const char *key) {
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(o, key);
    return it != NULL && !cJSON_IsNull(it);
}

/* Integer in [lo, hi]. Missing and not required: *out untouched (holds the default). */
static ems_err_t get_int(pctx_t *c, const cJSON *o, const char *pfx, const char *key, bool required,
                         long lo, long hi, int *out) {
    char p[80];
    mkpath(p, sizeof p, pfx, key);
    double d = 0;
    if (!has(o, key)) {
        return required ? fail(c, "%s: required", p) : EMS_OK;
    }
    if (get_num(c, o, pfx, key, required, &d) != EMS_OK) {
        return EMS_ERR_CONFIG;
    }
    if (d != floor(d)) {
        return fail(c, "%s: %g is not an integer", p, d);
    }
    if (d < (double)lo || d > (double)hi) {
        return fail(c, "%s: %.0f out of range %ld..%ld", p, d, lo, hi);
    }
    *out = (int)d;
    return EMS_OK;
}

static ems_err_t get_u32(pctx_t *c, const cJSON *o, const char *pfx, const char *key, long lo,
                         long hi, uint32_t *out) {
    int v = (int)*out;
    ems_err_t e = get_int(c, o, pfx, key, false, lo, hi, &v);
    *out = (uint32_t)v;
    return e;
}

static ems_err_t get_bool(pctx_t *c, const cJSON *o, const char *pfx, const char *key, bool *out) {
    char p[80];
    mkpath(p, sizeof p, pfx, key);
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(o, key);
    if (it == NULL || cJSON_IsNull(it)) {
        return EMS_OK;
    }
    if (!cJSON_IsBool(it)) {
        return fail(c, "%s: must be true or false", p);
    }
    *out = cJSON_IsTrue(it);
    return EMS_OK;
}

static ems_err_t get_str(pctx_t *c, const cJSON *o, const char *pfx, const char *key, bool required,
                         char *out, size_t outsz) {
    char p[80];
    mkpath(p, sizeof p, pfx, key);
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(o, key);
    if (it == NULL || cJSON_IsNull(it)) {
        return required ? fail(c, "%s: required", p) : EMS_OK;
    }
    if (!cJSON_IsString(it) || it->valuestring == NULL) {
        return fail(c, "%s: must be a string", p);
    }
    if (strlen(it->valuestring) >= outsz) {
        return fail(c, "%s: longer than %u characters", p, (unsigned)(outsz - 1));
    }
    (void)snprintf(out, outsz, "%s", it->valuestring);
    return EMS_OK;
}

/* Enum helper: value must be one of the listed strings, returns its index in *idx. */
static ems_err_t get_enum(pctx_t *c, const cJSON *o, const char *pfx, const char *key,
                          const char *const *names, size_t n, int *idx) {
    char p[80];
    char v[24];
    mkpath(p, sizeof p, pfx, key);
    v[0] = '\0';
    if (!has(o, key)) {
        return EMS_OK;
    }
    if (get_str(c, o, pfx, key, false, v, sizeof v) != EMS_OK) {
        return EMS_ERR_CONFIG;
    }
    for (size_t i = 0; i < n; i++) {
        if (strcmp(v, names[i]) == 0) {
            *idx = (int)i;
            return EMS_OK;
        }
    }
    char list[96] = "";
    for (size_t i = 0; i < n; i++) {
        size_t l = strlen(list);
        (void)snprintf(list + l, sizeof list - l, "%s%s", i ? "," : "", names[i]);
    }
    return fail(c, "%s: \"%s\" not in {%s}", p, v, list);
}

static void warn_unknown(pctx_t *c, const cJSON *o, const char *const *known) {
    for (const cJSON *it = o->child; it != NULL; it = it->next) {
        bool ok = false;
        for (size_t i = 0; known[i] != NULL; i++) {
            if (it->string != NULL && strcmp(it->string, known[i]) == 0) {
                ok = true;
                break;
            }
        }
        if (!ok) {
            c->warnings++;
        }
    }
}

static ems_err_t claim_pin(pctx_t *c, const char *path, int pin) {
    if (!ems_config_pin_allowed(pin)) {
        return fail(c, "%s=%d forbidden", path, pin);
    }
    if (c->pin_owner[pin][0] != '\0') {
        return fail(c, "%s=%d duplicate of %s", path, pin, c->pin_owner[pin]);
    }
    (void)snprintf(c->pin_owner[pin], sizeof c->pin_owner[pin], "%s", path);
    return EMS_OK;
}

static ems_err_t pin_field(pctx_t *c, const cJSON *o, const char *pfx, const char *key,
                           bool allow_unused, int *out) {
    char p[80];
    int v = allow_unused ? -1 : 0;
    mkpath(p, sizeof p, pfx, key);
    if (get_int(c, o, pfx, key, !allow_unused, -1, 1000, &v) != EMS_OK) {
        return EMS_ERR_CONFIG;
    }
    *out = v;
    if (v < 0 && allow_unused) {
        return EMS_OK;
    }
    return claim_pin(c, p, v);
}

/* ---- common sensor identity ---- */

static ems_err_t parse_ident(pctx_t *c, const cJSON *o, const char *pfx, ems_ident_t *id) {
    int ch = 0;
    char p[80];
    if (get_int(c, o, pfx, "ch", true, 0, EMS_MAX_CH - 1, &ch) != EMS_OK) {
        return EMS_ERR_CONFIG;
    }
    mkpath(p, sizeof p, pfx, "ch");
    if (c->ch_used[ch]) {
        return fail(c, "%s: %d duplicate ch", p, ch);
    }
    c->ch_used[ch] = true;
    id->ch = (uint8_t)ch;

    if (get_str(c, o, pfx, "name", true, id->name, sizeof id->name) != EMS_OK) {
        return EMS_ERR_CONFIG;
    }
    mkpath(p, sizeof p, pfx, "name");
    size_t nl = strlen(id->name);
    bool ok = nl >= 1;
    for (size_t i = 0; i < nl; i++) {
        char k = id->name[i];
        if (!((k >= 'a' && k <= 'z') || (k >= '0' && k <= '9') || k == '_')) {
            ok = false;
        }
    }
    if (!ok) {
        return fail(c, "%s: \"%s\" must match [a-z0-9_]{1,23}", p, id->name);
    }
    for (int i = 0; i < c->n_names; i++) {
        if (strcmp(c->names[i], id->name) == 0) {
            return fail(c, "%s: \"%s\" duplicate name", p, id->name);
        }
    }
    (void)snprintf(c->names[c->n_names++], sizeof c->names[0], "%s", id->name);

    (void)snprintf(id->title, sizeof id->title, "%s", id->name);
    if (get_str(c, o, pfx, "title", false, id->title, sizeof id->title) != EMS_OK) {
        return EMS_ERR_CONFIG;
    }
    id->enabled = true;
    return get_bool(c, o, pfx, "enabled", &id->enabled);
}

static const char *const k_ident[] = {"ch", "name", "title", "enabled", NULL};

static void warn_with(pctx_t *c, const cJSON *o, const char *const *extra) {
    const char *all[32];
    size_t n = 0;
    for (size_t i = 0; k_ident[i] != NULL; i++) {
        all[n++] = k_ident[i];
    }
    for (size_t i = 0; extra[i] != NULL && n < 30; i++) {
        all[n++] = extra[i];
    }
    all[n] = NULL;
    warn_unknown(c, o, all);
}

/* ---- sections ---- */

static ems_err_t parse_spi(pctx_t *c, const cJSON *root, ems_config_t *cfg) {
    static const char *const known[] = {"dev", "sclk", "mosi", "miso", "busSpeed", NULL};
    static const char *const devs[] = {"spi2", "spi3"};
    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "spi");
    if (arr == NULL) {
        return EMS_OK;
    }
    if (!cJSON_IsArray(arr)) {
        return fail(c, "spi: must be an array");
    }
    int n = cJSON_GetArraySize(arr);
    if (n > EMS_MAX_SPI) {
        return fail(c, "spi: more than %d buses", EMS_MAX_SPI);
    }
    for (int i = 0; i < n; i++) {
        const cJSON *o = cJSON_GetArrayItem(arr, i);
        char pfx[32];
        (void)snprintf(pfx, sizeof pfx, "spi[%d]", i);
        if (!cJSON_IsObject(o)) {
            return fail(c, "%s: must be an object", pfx);
        }
        warn_unknown(c, o, known);
        ems_spi_cfg_t *s = &cfg->spi[i];
        int d = -1;
        if (!has(o, "dev")) {
            return fail(c, "%s.dev: required", pfx);
        }
        if (get_enum(c, o, pfx, "dev", devs, 2, &d) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        s->dev = d + 2;
        for (int j = 0; j < i; j++) {
            if (cfg->spi[j].dev == s->dev) {
                return fail(c, "%s.dev: duplicate bus", pfx);
            }
        }
        char p[48];
        (void)snprintf(p, sizeof p, "%s.sclk", pfx);
        if (pin_field(c, o, pfx, "sclk", false, &s->sclk) != EMS_OK ||
            pin_field(c, o, pfx, "mosi", true, &s->mosi) != EMS_OK ||
            pin_field(c, o, pfx, "miso", false, &s->miso) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        s->speed_hz = 2000000;
        if (get_u32(c, o, pfx, "busSpeed", 1, 5000000, &s->speed_hz) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        cfg->n_spi = (uint8_t)(i + 1);
    }
    return EMS_OK;
}

static ems_err_t parse_i2c(pctx_t *c, const cJSON *root, ems_config_t *cfg) {
    static const char *const known[] = {"dev", "sda", "scl", "speed", NULL};
    static const char *const devs[] = {"i2c0"};
    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "i2c");
    if (arr == NULL) {
        return EMS_OK;
    }
    if (!cJSON_IsArray(arr)) {
        return fail(c, "i2c: must be an array");
    }
    int n = cJSON_GetArraySize(arr);
    if (n > EMS_MAX_I2C) {
        return fail(c, "i2c: more than %d buses", EMS_MAX_I2C);
    }
    for (int i = 0; i < n; i++) {
        const cJSON *o = cJSON_GetArrayItem(arr, i);
        char pfx[32];
        (void)snprintf(pfx, sizeof pfx, "i2c[%d]", i);
        if (!cJSON_IsObject(o)) {
            return fail(c, "%s: must be an object", pfx);
        }
        warn_unknown(c, o, known);
        ems_i2c_cfg_t *b = &cfg->i2c[i];
        int d = 0;
        if (get_enum(c, o, pfx, "dev", devs, 1, &d) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        b->dev = d;
        if (pin_field(c, o, pfx, "sda", false, &b->sda) != EMS_OK ||
            pin_field(c, o, pfx, "scl", false, &b->scl) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        b->speed_hz = 400000;
        if (get_u32(c, o, pfx, "speed", 1000, 1000000, &b->speed_hz) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        cfg->n_i2c = (uint8_t)(i + 1);
    }
    return EMS_OK;
}

static ems_err_t parse_tc(pctx_t *c, const cJSON *root, ems_config_t *cfg) {
    static const char *const known[] = {"dev", "gpio", "kind", "spiMode", "r0", "r0Offset", NULL};
    static const char *const devs[] = {"spi2", "spi3"};
    static const char *const kinds[] = {"MAX31855", "MAX31856", "MAX31856K", "MAX31856J",
                                        "MAX31856T"};
    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "thermocouples");
    if (arr == NULL) {
        return EMS_OK;
    }
    if (!cJSON_IsArray(arr)) {
        return fail(c, "thermocouples: must be an array");
    }
    int n = cJSON_GetArraySize(arr);
    if (n > EMS_MAX_TC) {
        return fail(c, "thermocouples: more than %d entries", EMS_MAX_TC);
    }
    for (int i = 0; i < n; i++) {
        const cJSON *o = cJSON_GetArrayItem(arr, i);
        char pfx[40];
        (void)snprintf(pfx, sizeof pfx, "thermocouples[%d]", i);
        if (!cJSON_IsObject(o)) {
            return fail(c, "%s: must be an object", pfx);
        }
        warn_with(c, o, known);
        ems_tc_cfg_t *t = &cfg->tc[i];
        if (parse_ident(c, o, pfx, &t->id) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        int d = -1;
        if (!has(o, "dev")) {
            return fail(c, "%s.dev: required", pfx);
        }
        if (get_enum(c, o, pfx, "dev", devs, 2, &d) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        int bus = -1;
        for (int j = 0; j < cfg->n_spi; j++) {
            if (cfg->spi[j].dev == d + 2) {
                bus = j;
            }
        }
        if (bus < 0) {
            return fail(c, "%s.dev: spi%d is not defined in \"spi\"", pfx, d + 2);
        }
        t->bus = (uint8_t)bus;
        char p[56];
        (void)snprintf(p, sizeof p, "%s.gpio", pfx);
        if (pin_field(c, o, pfx, "gpio", false, &t->gpio) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        int k = 0;
        if (!has(o, "kind")) {
            return fail(c, "%s.kind: required", pfx);
        }
        if (get_enum(c, o, pfx, "kind", kinds, 5, &k) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        t->chip = (k == 0) ? EMS_TC_MAX31855 : EMS_TC_MAX31856;
        t->tc_type = (k == 3) ? 0x02 : (k == 4) ? 0x07 : 0x03;
        int mode = (t->chip == EMS_TC_MAX31855) ? 0 : 1;
        if (get_int(c, o, pfx, "spiMode", false, 0, 3, &mode) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        t->spi_mode = (uint8_t)mode;
        t->r0_offset = 0;
        if (get_num(c, o, pfx, "r0", true, &t->r0) != EMS_OK ||
            get_num(c, o, pfx, "r0Offset", false, &t->r0_offset) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        if (t->chip == EMS_TC_MAX31856 && cfg->spi[bus].mosi < 0) {
            return fail(c, "spi[%d].mosi: MAX31856 (%s) needs mosi >= 0", bus, pfx);
        }
        cfg->n_tc = (uint8_t)(i + 1);
    }
    return EMS_OK;
}

static ems_err_t parse_adc(pctx_t *c, const cJSON *root, ems_config_t *cfg) {
    static const char *const known[] = {"kind",        "dev",        "addr",          "channel",
                                        "channel_neg", "gain_mv",    "dr_sps",        "r0",
                                        "r0Offset",    "value_type", "average_level", NULL};
    static const char *const kinds[] = {"ADS1115"};
    static const char *const devs[] = {"i2c0"};
    static const char *const vts[] = {"float", "int"};
    static const int gains[] = {6144, 4096, 2048, 1024, 512, 256};
    static const int rates[] = {8, 16, 32, 64, 128, 250, 475, 860};
    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "adc");
    if (arr == NULL) {
        return EMS_OK;
    }
    if (!cJSON_IsArray(arr)) {
        return fail(c, "adc: must be an array");
    }
    int n = cJSON_GetArraySize(arr);
    if (n > EMS_MAX_ADC) {
        return fail(c, "adc: more than %d entries", EMS_MAX_ADC);
    }
    for (int i = 0; i < n; i++) {
        const cJSON *o = cJSON_GetArrayItem(arr, i);
        char pfx[24];
        char p[48];
        (void)snprintf(pfx, sizeof pfx, "adc[%d]", i);
        if (!cJSON_IsObject(o)) {
            return fail(c, "%s: must be an object", pfx);
        }
        warn_with(c, o, known);
        ems_adc_cfg_t *a = &cfg->adc[i];
        if (parse_ident(c, o, pfx, &a->id) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        int z = 0;
        if (get_enum(c, o, pfx, "kind", kinds, 1, &z) != EMS_OK ||
            get_enum(c, o, pfx, "dev", devs, 1, &z) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        if (cfg->n_i2c == 0) {
            return fail(c, "%s.dev: i2c0 is not defined in \"i2c\"", pfx);
        }
        char as[8] = "0x48";
        if (get_str(c, o, pfx, "addr", false, as, sizeof as) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        char *end = NULL;
        long av = strtol(as, &end, 16);
        (void)snprintf(p, sizeof p, "%s.addr", pfx);
        if (end == as || *end != '\0' || av < 0x48 || av > 0x4B) {
            return fail(c, "%s: \"%s\" not in {0x48..0x4B}", p, as);
        }
        a->addr = (uint8_t)av;
        int ch = 0;
        if (get_int(c, o, pfx, "channel", true, 0, 3, &ch) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        a->channel = ch;
        a->channel_neg = -1;
        if (get_int(c, o, pfx, "channel_neg", false, 0, 3, &a->channel_neg) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        if (a->channel_neg >= 0) {
            bool okp = (ch == 0 && (a->channel_neg == 1 || a->channel_neg == 3)) ||
                       (ch == 1 && a->channel_neg == 3) || (ch == 2 && a->channel_neg == 3);
            if (!okp) {
                return fail(c, "%s.channel_neg: pair %d-%d not in {0-1,0-3,1-3,2-3}", pfx, ch,
                            a->channel_neg);
            }
        }
        a->gain_mv = 6144;
        a->dr_sps = 128;
        if (get_int(c, o, pfx, "gain_mv", false, -100000, 100000, &a->gain_mv) != EMS_OK ||
            get_int(c, o, pfx, "dr_sps", false, -100000, 100000, &a->dr_sps) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        bool g = false, r = false;
        for (size_t j = 0; j < 6; j++) {
            g = g || gains[j] == a->gain_mv;
        }
        for (size_t j = 0; j < 8; j++) {
            r = r || rates[j] == a->dr_sps;
        }
        if (!g) {
            return fail(c, "%s.gain_mv: %d not in {6144,4096,2048,1024,512,256}", pfx, a->gain_mv);
        }
        if (!r) {
            return fail(c, "%s.dr_sps: %d not in {8,16,32,64,128,250,475,860}", pfx, a->dr_sps);
        }
        a->r0_offset = 0;
        if (get_num(c, o, pfx, "r0", true, &a->r0) != EMS_OK ||
            get_num(c, o, pfx, "r0Offset", false, &a->r0_offset) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        int vt = 0;
        if (get_enum(c, o, pfx, "value_type", vts, 2, &vt) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        a->vt = (vt == 1) ? EMS_VT_INT : EMS_VT_FLOAT;
        a->average_level = 0;
        if (get_int(c, o, pfx, "average_level", false, 0, 100000, &a->average_level) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        cfg->n_adc = (uint8_t)(i + 1);
    }
    return EMS_OK;
}

static ems_err_t parse_rpm(pctx_t *c, const cJSON *root, ems_config_t *cfg) {
    static const char *const known[] = {"kind",  "gpio",     "edge",      "ppr",       "window_ms",
                                        "alpha", "mindelta", "maxgap_ms", "glitch_ns", NULL};
    static const char *const kinds[] = {"pcnt"};
    static const char *const edges[] = {"rising", "falling"};
    const cJSON *o = cJSON_GetObjectItemCaseSensitive(root, "rpm");
    if (o == NULL || cJSON_IsNull(o)) {
        return EMS_OK;
    }
    if (!cJSON_IsObject(o)) {
        return fail(c, "rpm: must be an object or null");
    }
    warn_with(c, o, known);
    ems_rpm_cfg_t *r = &cfg->rpm;
    if (parse_ident(c, o, "rpm", &r->id) != EMS_OK) {
        return EMS_ERR_CONFIG;
    }
    int z = 0;
    if (get_enum(c, o, "rpm", "kind", kinds, 1, &z) != EMS_OK) {
        return EMS_ERR_CONFIG;
    }
    if (pin_field(c, o, "rpm", "gpio", false, &r->gpio) != EMS_OK) {
        return EMS_ERR_CONFIG;
    }
    int e = 1;
    if (get_enum(c, o, "rpm", "edge", edges, 2, &e) != EMS_OK) {
        return EMS_ERR_CONFIG;
    }
    r->edge_rising = (e == 0);
    r->ppr = 4;
    r->window_ms = 250;
    r->alpha = 0.2;
    r->mindelta = 5;
    r->maxgap_ms = 3000;
    r->glitch_ns = 1000;
    if (get_int(c, o, "rpm", "ppr", false, 1, 1000, &r->ppr) != EMS_OK ||
        get_u32(c, o, "rpm", "window_ms", 10, 10000, &r->window_ms) != EMS_OK ||
        get_num(c, o, "rpm", "alpha", false, &r->alpha) != EMS_OK ||
        get_int(c, o, "rpm", "mindelta", false, 0, 100000, &r->mindelta) != EMS_OK ||
        get_u32(c, o, "rpm", "maxgap_ms", 0, 3600000, &r->maxgap_ms) != EMS_OK ||
        get_u32(c, o, "rpm", "glitch_ns", 0, 12500, &r->glitch_ns) != EMS_OK) {
        return EMS_ERR_CONFIG;
    }
    if (r->alpha < 0.0) {
        r->alpha = 0.0;
    } else if (r->alpha > 1.0) {
        r->alpha = 1.0;
    }
    r->present = true;
    return EMS_OK;
}

static ems_err_t parse_disc(pctx_t *c, const cJSON *root, ems_config_t *cfg) {
    static const char *const known[] = {"kind", "gpio", "activeLow", "debounce", "resend_ms", NULL};
    static const char *const kinds[] = {"GPIO"};
    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "discretes");
    if (arr == NULL) {
        return EMS_OK;
    }
    if (!cJSON_IsArray(arr)) {
        return fail(c, "discretes: must be an array");
    }
    int n = cJSON_GetArraySize(arr);
    if (n > EMS_MAX_DISC) {
        return fail(c, "discretes: more than %d entries", EMS_MAX_DISC);
    }
    for (int i = 0; i < n; i++) {
        const cJSON *o = cJSON_GetArrayItem(arr, i);
        char pfx[32];
        (void)snprintf(pfx, sizeof pfx, "discretes[%d]", i);
        if (!cJSON_IsObject(o)) {
            return fail(c, "%s: must be an object", pfx);
        }
        warn_with(c, o, known);
        ems_disc_cfg_t *d = &cfg->disc[i];
        int z = 0;
        if (parse_ident(c, o, pfx, &d->id) != EMS_OK ||
            get_enum(c, o, pfx, "kind", kinds, 1, &z) != EMS_OK ||
            pin_field(c, o, pfx, "gpio", false, &d->gpio) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        d->active_low = true;
        d->debounce = 3;
        d->resend_ms = 5000;
        if (get_bool(c, o, pfx, "activeLow", &d->active_low) != EMS_OK ||
            get_int(c, o, pfx, "debounce", false, 1, 255, &d->debounce) != EMS_OK ||
            get_u32(c, o, pfx, "resend_ms", 100, 3600000, &d->resend_ms) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
        cfg->n_disc = (uint8_t)(i + 1);
    }
    return EMS_OK;
}

static ems_err_t parse_top(pctx_t *c, const cJSON *root, ems_config_t *cfg) {
    static const char *const known[] = {
        "url", "alertUrl", "alertAfterFailures", "linkMode", "nodeId", "usb",       "wifi", "ble",
        "spi", "i2c",      "thermocouples",      "adc",      "rpm",    "discretes", NULL};
    static const char *const modes[] = {"failover", "all"};
    warn_unknown(c, root, known);
    (void)snprintf(cfg->url, sizeof cfg->url, "%s", "http://192.168.10.1/setEMS");
    cfg->alert_after_failures = 5;
    cfg->node_id = 4;
    cfg->usb.enabled = true;
    cfg->usb.hb_timeout_ms = 2000;
    int mode = 0;
    if (get_str(c, root, "", "url", false, cfg->url, sizeof cfg->url) != EMS_OK ||
        get_str(c, root, "", "alertUrl", false, cfg->alert_url, sizeof cfg->alert_url) != EMS_OK ||
        get_int(c, root, "", "alertAfterFailures", false, 0, 1000, &cfg->alert_after_failures) !=
            EMS_OK ||
        get_enum(c, root, "", "linkMode", modes, 2, &mode) != EMS_OK ||
        get_int(c, root, "", "nodeId", false, 1, 255, &cfg->node_id) != EMS_OK) {
        return EMS_ERR_CONFIG;
    }
    cfg->link_mode = (mode == 1) ? EMS_LINK_ALL : EMS_LINK_FAILOVER;

    const cJSON *u = cJSON_GetObjectItemCaseSensitive(root, "usb");
    if (u != NULL && !cJSON_IsNull(u)) {
        static const char *const ku[] = {"enabled", "hbTimeout_ms", NULL};
        if (!cJSON_IsObject(u)) {
            return fail(c, "usb: must be an object");
        }
        warn_unknown(c, u, ku);
        if (get_bool(c, u, "usb", "enabled", &cfg->usb.enabled) != EMS_OK ||
            get_u32(c, u, "usb", "hbTimeout_ms", 100, 600000, &cfg->usb.hb_timeout_ms) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
    }
    const cJSON *w = cJSON_GetObjectItemCaseSensitive(root, "wifi");
    if (w != NULL && !cJSON_IsNull(w)) {
        static const char *const kw[] = {"enabled", "ssid", "psk", NULL};
        if (!cJSON_IsObject(w)) {
            return fail(c, "wifi: must be an object");
        }
        warn_unknown(c, w, kw);
        if (get_bool(c, w, "wifi", "enabled", &cfg->wifi.enabled) != EMS_OK ||
            get_str(c, w, "wifi", "ssid", false, cfg->wifi.ssid, sizeof cfg->wifi.ssid) != EMS_OK ||
            get_str(c, w, "wifi", "psk", false, cfg->wifi.psk, sizeof cfg->wifi.psk) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
    }
    const cJSON *b = cJSON_GetObjectItemCaseSensitive(root, "ble");
    if (b != NULL && !cJSON_IsNull(b)) {
        static const char *const kb[] = {"enabled", NULL};
        if (!cJSON_IsObject(b)) {
            return fail(c, "ble: must be an object");
        }
        warn_unknown(c, b, kb);
        if (get_bool(c, b, "ble", "enabled", &cfg->ble.enabled) != EMS_OK) {
            return EMS_ERR_CONFIG;
        }
    }
    return EMS_OK;
}

ems_err_t ems_config_parse(const char *json, size_t len, ems_config_t *out, char *err,
                           size_t errlen) {
    if (err != NULL && errlen > 0) {
        err[0] = '\0';
    }
    if (json == NULL || out == NULL) {
        return EMS_ERR_ARG;
    }
    pctx_t *c = calloc(1, sizeof *c);
    ems_config_t *cfg = calloc(1, sizeof *cfg);
    if (c == NULL || cfg == NULL) {
        free(c);
        free(cfg);
        return EMS_ERR_OVERFLOW;
    }
    c->err = err;
    c->errlen = errlen;
    ems_err_t rc = EMS_ERR_CONFIG;
    cJSON *root = cJSON_ParseWithLength(json, len);
    if (root == NULL) {
        (void)fail(c, "json: parse error");
    } else if (!cJSON_IsObject(root)) {
        (void)fail(c, "json: top level must be an object");
    } else if (parse_top(c, root, cfg) == EMS_OK && parse_spi(c, root, cfg) == EMS_OK &&
               parse_i2c(c, root, cfg) == EMS_OK && parse_tc(c, root, cfg) == EMS_OK &&
               parse_adc(c, root, cfg) == EMS_OK && parse_rpm(c, root, cfg) == EMS_OK &&
               parse_disc(c, root, cfg) == EMS_OK) {
        cfg->warnings = c->warnings;
        *out = *cfg; /* all or nothing (REQ-CFG-008) */
        rc = EMS_OK;
    }
    cJSON_Delete(root);
    free(c);
    free(cfg);
    return rc;
}
