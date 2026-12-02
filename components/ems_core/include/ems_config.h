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
#ifndef EMS_CONFIG_H
#define EMS_CONFIG_H

#include "ems_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EMS_MAX_TC 12
#define EMS_MAX_ADC 8
#define EMS_MAX_DISC 8
#define EMS_MAX_CH 64
#define EMS_MAX_SPI 2
#define EMS_MAX_I2C 1

typedef struct {
    uint8_t ch;
    bool enabled;
    char name[24];
    char title[32];
} ems_ident_t;

typedef struct {
    int dev; /* 2 = SPI2_HOST, 3 = SPI3_HOST */
    int sclk, mosi, miso;
    uint32_t speed_hz;
} ems_spi_cfg_t;

typedef struct {
    int dev; /* 0 */
    int sda, scl;
    uint32_t speed_hz;
} ems_i2c_cfg_t;

typedef enum { EMS_TC_MAX31855 = 0, EMS_TC_MAX31856 = 1 } ems_tc_chip_t;

typedef struct {
    ems_ident_t id;
    uint8_t bus; /* index into ems_config_t.spi[] */
    int gpio;    /* CS */
    ems_tc_chip_t chip;
    uint8_t tc_type; /* MAX31856 CR1 type nibble: K 0x03, J 0x02, T 0x07 */
    uint8_t spi_mode;
    double r0, r0_offset;
} ems_tc_cfg_t;

typedef struct {
    ems_ident_t id;
    uint8_t addr;
    int channel;
    int channel_neg; /* -1 = single-ended */
    int gain_mv;
    int dr_sps;
    double r0, r0_offset;
    ems_value_type_t vt;
    int average_level;
} ems_adc_cfg_t;

typedef struct {
    bool present;
    ems_ident_t id;
    int gpio;
    bool edge_rising;
    int ppr;
    uint32_t window_ms;
    double alpha;
    int mindelta;
    uint32_t maxgap_ms;
    uint32_t glitch_ns;
} ems_rpm_cfg_t;

typedef struct {
    ems_ident_t id;
    int gpio;
    bool active_low;
    int debounce;
    uint32_t resend_ms;
} ems_disc_cfg_t;

typedef enum { EMS_LINK_FAILOVER = 0, EMS_LINK_ALL = 1 } ems_link_mode_t;

typedef struct {
    char url[128];
    char alert_url[128]; /* "" = derive from url */
    int alert_after_failures;
    ems_link_mode_t link_mode;
    int node_id;
    struct {
        bool enabled;
        uint32_t hb_timeout_ms;
    } usb;
    struct {
        bool enabled;
        char ssid[33];
        char psk[65];
    } wifi;
    struct {
        bool enabled;
    } ble;
    uint8_t n_spi, n_i2c, n_tc, n_adc, n_disc;
    ems_spi_cfg_t spi[EMS_MAX_SPI];
    ems_i2c_cfg_t i2c[EMS_MAX_I2C];
    ems_tc_cfg_t tc[EMS_MAX_TC];
    ems_adc_cfg_t adc[EMS_MAX_ADC];
    ems_rpm_cfg_t rpm;
    ems_disc_cfg_t disc[EMS_MAX_DISC];
    int warnings; /* unknown fields ignored (REQ-CFG-001) */
} ems_config_t;

/* Parses and validates a JSON config (architecture section 10). All or nothing: on error *out is
 * left untouched and err (if not NULL) holds "<path>: <problem>". Returns EMS_OK, EMS_ERR_CONFIG
 * or EMS_ERR_ARG. */
ems_err_t ems_config_parse(const char *json, size_t len, ems_config_t *out, char *err,
                           size_t errlen);

/* Returns true when GPIO n is in the allow-list {1,2,4-18,21,35-42,47,48}. */
bool ems_config_pin_allowed(int n);

#ifdef __cplusplus
}
#endif

#endif
