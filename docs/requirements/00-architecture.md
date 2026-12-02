# 00: Architecture (binding for all work packages)

This document fixes the code structure, the interfaces and the shared conventions. A work
package may **add** to it, in its architecture commit. It must not contradict it without
owner approval.

## 1. Toolchain

| Item | Value |
|---|---|
| Framework | **ESP-IDF v5.4.x** (CI image `espressif/idf:release-v5.4`) |
| Language | C17 (`-std=gnu17`), no C++ in firmware |
| Target | `esp32s3` |
| Host tests | CMake ≥ 3.16, gcc or clang, **Unity v2.6.0** and **cJSON v1.7.18**, both via `FetchContent` (cJSON matches the version bundled in IDF `components/json`) |
| Formatter | clang-format ≥ 14, `.clang-format` in the repo (LLVM base, 4-space indent, 100 cols) |
| Managed components | `joltwallet/littlefs` (config filesystem). NimBLE comes from IDF |

## 2. Repository layout (exact)

```
rb-ems-esp32/
├── CMakeLists.txt                 # IDF project "rb-ems-esp32"
├── sdkconfig.defaults             # §11
├── partitions.csv                 # §12
├── Makefile                       # §13
├── .clang-format
├── .github/workflows/ci.yml
├── .github/ISSUE_TEMPLATE/requirement.md   # copied from rb-ems-go
├── LICENSE  README.md  CLAUDE.md
├── version.txt                    # "0.1.0", firmware semantic version
├── config/ems.json                # default config (§9.3), LittleFS image + embedded fallback
├── main/
│   ├── CMakeLists.txt  idf_component.yml
│   └── app_main.c
├── components/
│   ├── ems_core/                  # PURE C, NO IDF/FreeRTOS includes (enforced by CI grep)
│   │   ├── CMakeLists.txt         # works both as IDF component and as plain CMake lib
│   │   ├── include/
│   │   │   ems_types.h  ems_decode.h  ems_max3185x.h  ems_ads1115.h  ems_scale.h
│   │   │   ems_rpm.h  ems_debounce.h  ems_alert.h  ems_crc.h  ems_proto.h  ems_config.h
│   │   └── src/  (one .c per header)
│   │       # WPs add more pure modules under the same rules: ems_store_core (WP00),
│   │       # ems_usb_sched (WP02), ems_adc_cycle (WP03), ems_linkpolicy (WP07), ems_sys/ems_led (WP09)
│   ├── ems_platform/              # IDF glue: spi/i2c callbacks, time, log
│   ├── ems_store/
│   ├── ems_tc/
│   ├── ems_adc/
│   ├── ems_rpm/
│   ├── ems_discrete/
│   ├── ems_link/                  # link_manager.c link_usb.c link_wifi.c link_ble.c
│   └── ems_status/                # status LED + watchdog helpers
├── test/host/
│   ├── CMakeLists.txt             # builds ems_core + tests, registers with ctest
│   ├── fakes/                     # fake SPI/I2C/clock/http implementations
│   └── test_*.c                   # one file per ems_core module
└── docs/ …
```

## 3. Layering rules

- **REQ-GEN-001** `components/ems_core` **shall not** include any header from ESP-IDF,
  FreeRTOS or newlib-esp (`esp_*.h`, `freertos/*`, `driver/*`, `sdkconfig.h`). It shall
  use only the C standard library and cJSON. CI shall enforce this with
  `! grep -rE '#include *[<"](esp_|freertos/|driver/|sdkconfig)' components/ems_core`.
- **REQ-GEN-002** All chip framing (the sequence of SPI/I2C transactions) **shall** live in
  `ems_core`, behind the callback interfaces of §4.1. Host tests can then verify framing
  with fakes, as rb-ems-go does with `fakeSpiConn` / `fakeADS1115`.
- **REQ-GEN-003** Platform components **shall** stay thin. They create tasks, install
  drivers, provide callbacks, and move data between `ems_core` and `ems_store`. Logic
  that can be tested belongs in `ems_core`.
- **REQ-GEN-004** No dynamic allocation after boot. Allocate at init from the config size,
  or statically. `malloc` is allowed only during `app_main` init.
- **REQ-GEN-005** No task may block indefinitely. Every driver call has a timeout ≤ 100 ms,
  except HTTP (1 s) and USB writes (20 ms).

## 4. ems_core interfaces

All functions return `ems_err_t` unless noted otherwise. Error strings for logging come
from `ems_err_str()`.

### 4.1 Types and callbacks (`ems_types.h`)

```c
typedef enum {
    EMS_OK = 0,
    EMS_ERR_BUS,          // transport failed (SPI/I2C/HTTP error)
    EMS_ERR_NO_RESPONSE,  // chip absent: all-zero / all-one frames
    EMS_ERR_FAULT,        // chip reports a sensor fault (e.g. MAX31855 OC/SCG/SCV)
    EMS_ERR_TIMEOUT,      // conversion not ready in time
    EMS_ERR_ARG,          // invalid parameter (gain, rate, channel, pair...)
    EMS_ERR_CONFIG,       // config invalid
    EMS_ERR_OVERFLOW,     // buffer too small
    EMS_ERR_CRC, EMS_ERR_PARSE, EMS_ERR_VERSION, EMS_ERR_UNKNOWN,  // protocol line errors (WP02)
} ems_err_t;

typedef enum { EMS_ST_OK = 0, EMS_ST_FAULT = 1, EMS_ST_NOT_CONFIGURED = 2 } ems_status_t;
typedef enum { EMS_VT_FLOAT = 0, EMS_VT_INT = 1 } ems_value_type_t;

/* One full-duplex SPI transaction with CS asserted for its whole duration.
 * tx may be NULL (send 0x00), rx may be NULL (discard). Returns EMS_OK or EMS_ERR_BUS. */
typedef ems_err_t (*ems_spi_xfer_fn)(void *ctx, const uint8_t *tx, uint8_t *rx, size_t len);

/* I2C write-then-read to 7-bit addr. wlen or rlen may be 0. */
typedef ems_err_t (*ems_i2c_xfer_fn)(void *ctx, uint8_t addr,
                                     const uint8_t *w, size_t wlen, uint8_t *r, size_t rlen);

typedef struct {
    void     (*delay_ms)(void *ctx, uint32_t ms);
    uint32_t (*now_ms)(void *ctx);
    void      *ctx;
} ems_clock_t;
```

### 4.2 Decoders (`ems_decode.h`): pure functions, 1:1 ports of rb-ems-go

```c
typedef struct { double tc_c; double internal_c; bool fault; bool oc, scg, scv; } max31855_result_t;
max31855_result_t ems_decode_max31855(uint32_t raw);          // main/egt.go decodeMAX31855
double            ems_decode_max31856_ltc(const uint8_t b[3]); // 19-bit, LSB 0.0078125 °C
```

The full specs and test vectors are in WP01 (TC) and WP03 (ADS1115).

### 4.3 Chip drivers over callbacks (`ems_max3185x.h`, `ems_ads1115.h`)

```c
typedef struct { ems_spi_xfer_fn xfer; void *ctx; } ems_spi_dev_t;

ems_err_t ems_max31855_read(const ems_spi_dev_t *d, double *temp_c);
ems_err_t ems_max31856_init(const ems_spi_dev_t *d, uint8_t tc_type);         // D1
ems_err_t ems_max31856_read(const ems_spi_dev_t *d, uint8_t tc_type, double *temp_c, bool *reinit);

typedef struct { ems_i2c_xfer_fn xfer; void *ctx; const ems_clock_t *clk; } ems_i2c_bus_t;
typedef struct { uint8_t addr; int channel; int channel_neg; /* -1 = single-ended */
                 int gain_mv; int dr_sps; bool clamp0; } ems_ads1115_opts_t;
ems_err_t ems_ads1115_read(const ems_i2c_bus_t *b, const ems_ads1115_opts_t *o, double *volts);
```

### 4.4 Processing (`ems_scale.h`, `ems_rpm.h`, `ems_debounce.h`)

```c
double ems_scale(double raw, double r0, double r0_offset);   // raw*r0 + r0Offset

typedef struct { float level; bool init; float state; } ems_avg_t;   // ADC average_level filter
float  ems_avg_apply(ems_avg_t *f, int level, float v);

typedef struct { int ppr; uint32_t window_ms; double alpha; bool init; double ema; } ems_rpm_t;
int    ems_rpm_update(ems_rpm_t *r, uint32_t pulses, double *raw_rpm);    // returns smoothed RPM
typedef struct { int min_delta; uint32_t max_gap_ms; int last_sent; uint32_t last_sent_ms; bool any; } ems_rpm_send_t;
bool   ems_rpm_should_send(const ems_rpm_send_t *s, int rpm, uint32_t now_ms);
void   ems_rpm_mark_sent(ems_rpm_send_t *s, int rpm, uint32_t now_ms);

typedef struct { uint8_t n_required; uint8_t count; int candidate; int stable; bool valid; } ems_debounce_t;
bool   ems_debounce_feed(ems_debounce_t *d, int level);   // true when 'stable' changed (or first valid)
```

### 4.5 Alerts (`ems_alert.h`): port of rb-ems-go `alert.go`

```c
/* post: send JSON body to the alert URL. Fills *http_status, and *id when the answer has {"Id":n}.
 * Returns EMS_OK on transport success (any status), EMS_ERR_BUS on transport failure. */
typedef ems_err_t (*ems_alert_post_fn)(void *ctx, const char *json, int *http_status, int *id, bool *has_id);
typedef struct { ems_alert_post_fn post; void *ctx; int threshold; /* + per-probe state table */ } ems_alert_tracker_t;
void ems_alert_init(ems_alert_tracker_t *t, int threshold, ems_alert_post_fn post, void *ctx);
void ems_alert_failure(ems_alert_tracker_t *t, int probe_idx, const char *name, const char *title);
void ems_alert_success(ems_alert_tracker_t *t, int probe_idx, const char *name);
ems_err_t ems_alert_derive_url(const char *alert_url, const char *data_url, char *out, size_t n);
```

Full semantics are in WP07.

### 4.6 Protocol (`ems_crc.h`, `ems_proto.h`)

```c
uint16_t ems_crc16_ccitt_false(const uint8_t *p, size_t n);   // "123456789" -> 0x29B1

typedef struct { const char *name; float value; ems_value_type_t vt; ems_status_t st; uint8_t ch; uint8_t seq; } ems_proto_item_t;
/* Builds one data line "<json>*XXXX\n" of kind 'd' (partial) or 's' (snapshot). Returns bytes
 * written, or <0 on overflow. Items are sorted by ch inside. */
int ems_proto_data_line(char *buf, size_t n, char kind, uint16_t seq, uint32_t t_ms,
                        const ems_proto_item_t *items, size_t count);
/* Leading items that fit in one line of max_line bytes (the USB split, REQ-USB-021). */
size_t ems_proto_data_fit(const ems_proto_item_t *items, size_t count, size_t max_line);
int ems_proto_hb_line(char *buf, size_t n, const ems_hb_info_t *hb);
/* Parses one received line (without '\n'): checks the CRC, v==1, k=="hb". */
ems_err_t ems_proto_parse_host_line(const char *line, size_t len, ems_host_msg_t *out);
int ems_proto_http_payload(char *buf, size_t n, const ems_proto_item_t *items, size_t count);
void ems_proto_ble_frame(uint8_t out[9], uint8_t ch, uint8_t node, ems_status_t st, uint8_t seq, float v);
```

### 4.7 Config (`ems_config.h`)

```c
ems_err_t ems_config_parse(const char *json, size_t len, ems_config_t *out,
                           char *err, size_t errlen);   // parse + validate (§10)
```

`ems_config_t` holds fixed-size arrays (`EMS_MAX_TC 12`, `EMS_MAX_ADC 8`,
`EMS_MAX_DISC 8`, `EMS_MAX_CH 64`). Strings are fixed-length char arrays (`name[24]`,
`title[32]`, `url[128]`, `ssid[33]`, `psk[65]`).

## 5. Store (`ems_store`)

- **REQ-STO-001** A single table of `EMS_MAX_CH` entries, indexed by **`ch`**. Each entry
  holds `name`, `title`, `vt`, `configured`, `value`, `status`, `seq` (uint8, incremented
  on each publish), `updated_ms`, and a per-consumer `dirty` bitmask (`EMS_CONS_USB`,
  `EMS_CONS_WIFI`, `EMS_CONS_BLE`).
- **REQ-STO-002** API:
  ```c
  void ems_store_init(const ems_config_t *cfg);     // marks configured channels
  void ems_store_publish(uint8_t ch, float value, ems_status_t st);  // sets all dirty bits
  size_t ems_store_take_dirty(uint32_t consumer, ems_proto_item_t *out, size_t max); // clears that bit
  size_t ems_store_snapshot(ems_proto_item_t *out, size_t max);      // all configured channels
  ```
- **REQ-STO-003** Protected by one FreeRTOS mutex. A critical section holds no I/O and
  takes < 50 µs.
- **REQ-STO-004** A channel that has not been updated for `3 × its actual period` (TC 3 s,
  ADC 3 × the computed cycle length, minimum 3 s, RPM 3 × window, discretes 3 s with the
  1 s refresh) is reported as **FAULT** by `snapshot` and `take_dirty`. Stale
  data shall never look fresh.

## 6. Task model

| Task | Component | Prio | Stack | Core | Period | WDT |
|---|---|---|---|---|---|---|
| `tc_a` | ems_tc | 6 | 4096 | 1 | 1000 ms cycle | yes |
| `tc_b` | ems_tc | 6 | 4096 | 1 | 1000 ms cycle | yes |
| `adc` | ems_adc | 6 | 4096 | 1 | 1000 ms cycle | yes |
| `rpm` | ems_rpm | 8 | 3072 | 1 | 250 ms (`vTaskDelayUntil`) | yes |
| `disc` | ems_discrete | 7 | 2048 | 1 | 20 ms | yes |
| `link_usb` | ems_link | 5 | 4096 | 0 | 250 ms TX / RX blocking ≤ 50 ms | yes |
| `link_wifi` | ems_link | 4 | 6144 | 0 | 250 ms | yes |
| `link_ble` | ems_link | 4 | 4096 | 0 | 250 ms | yes |
| `status` | ems_status | 2 | 2048 | 0 | 100 ms | yes |

- **REQ-GEN-010** Every task subscribes to the **Task Watchdog** (timeout 5 s, panic → reset).
  A task feeds it once per loop iteration.
- **REQ-GEN-011** A failing bus, chip or link **shall not** stop or delay any other task by
  more than its own timeouts.
- **REQ-GEN-012** Tasks for disabled features (no sensors of that kind, link disabled) are
  not created.

## 7. Logging and errors

- `ESP_LOGx` with one TAG per component (`"tc"`, `"adc"`, `"rpm"`, `"disc"`, `"usb"`,
  `"wifi"`, `"ble"`, `"cfg"`, `"store"`). `ems_core` does not log. It returns codes, and
  the caller logs them.
- **REQ-GEN-020** A persistent fault logs once on entry and once on recovery. It must not
  log every cycle (rate-limit to 1 line/10 s per channel).
- **REQ-GEN-021** The console is **UART0 only** (§11). Nothing may write to the
  USB-Serial-JTAG port except `link_usb`.

## 8. Boot sequence (`app_main`)

1. Log banner: version, IDF version, reset reason.
2. Mount LittleFS `storage` at `/cfg` (read-only use). Read `/cfg/ems.json`.
3. `ems_config_parse`. If it fails, log the error, set the `cfgErr` flag, and parse the
   **embedded default** (`config/ems.json` embedded with `EMBED_TXTFILES`). If that also
   fails, it is a build bug: `abort()`.
4. `ems_store_init`, then start the sensor tasks (§6), then the links, then the status task.
5. `app_main` returns. The tasks run forever.

## 9. Config

### 9.1 Top level

| Field | Type | Default | Notes |
|---|---|---|---|
| `url` | string | `http://192.168.10.1/setEMS` | WiFi data endpoint |
| `alertUrl` | string | derived from `url` | rb-ems-go semantics |
| `alertAfterFailures` | int | 5 | 0 = alerts off (WiFi). The bridge has its own |
| `linkMode` | `"failover"` \| `"all"` | `"failover"` | |
| `nodeId` | int 1–255 | 4 | |
| `usb` | object | `{enabled:true, hbTimeout_ms:2000}` | |
| `wifi` | object | `{enabled:false, ssid:"", psk:""}` | disabled until WP07 |
| `ble` | object | `{enabled:false}` | disabled until WP08 |
| `spi` | array | | bus definitions |
| `i2c` | array | | bus definitions |
| `thermocouples`, `adc`, `discretes` | arrays | `[]` | |
| `rpm` | object \| null | null | |

### 9.2 Per-sensor common fields

`ch` (0–63, unique), `name` (`[a-z0-9_]{1,23}`, unique), `title` (≤ 31 chars, default
`name`), `enabled` (bool, default true; disabled = NOT_CONFIGURED, no task work).

- **TC:** `dev` (`spi2`\|`spi3`), `gpio` (CS), `kind` (`MAX31855`, `MAX31856`, `MAX31856K`,
  `MAX31856J`, `MAX31856T`), `spiMode` (0–3), `r0` (**required**), `r0Offset` (default 0).
- **ADC:** `kind` `ADS1115`, `dev` `i2c0`, `addr` (`"0x48"`–`"0x4B"`), `channel` 0–3,
  `channel_neg` (optional), `gain_mv` (default 6144), `dr_sps` (default 128), `r0`
  (**required**), `r0Offset`, `value_type` (`float`\|`int`), `average_level` (≥ 0).
- **RPM:** `kind` `pcnt`, `gpio`, `edge` (`rising`\|`falling`), `ppr` (≥ 1, default 4),
  `window_ms` (default 250), `alpha` (clamped 0–1, default 0.2), `mindelta` (default 5),
  `maxgap_ms` (default 3000), `glitch_ns` (default 1000, max 12500 per PCNT limits).
- **Discrete:** `kind` `GPIO`, `gpio`, `activeLow` (default true), `debounce` samples
  (default 3), `resend_ms` (default 5000).
- **SPI bus:** `dev`, `sclk`, `mosi` (−1 allowed if all devices are MAX31855), `miso`,
  `busSpeed` (Hz, default 2 000 000, max 5 000 000).
- **I2C bus:** `dev` `i2c0`, `sda`, `scl`, `speed` (default 400 000).

### 9.3 Default `config/ems.json` (ship exactly this)

```json
{
  "url": "http://192.168.10.1/setEMS",
  "alertAfterFailures": 5,
  "linkMode": "failover",
  "nodeId": 4,
  "usb":  { "enabled": true, "hbTimeout_ms": 2000 },
  "wifi": { "enabled": false, "ssid": "", "psk": "" },
  "ble":  { "enabled": false },
  "spi": [
    { "dev": "spi2", "sclk": 12, "mosi": 11, "miso": 13, "busSpeed": 2000000 },
    { "dev": "spi3", "sclk": 42, "mosi": 41, "miso": 40, "busSpeed": 2000000 }
  ],
  "i2c": [ { "dev": "i2c0", "sda": 8, "scl": 9, "speed": 400000 } ],
  "thermocouples": [
    { "ch": 0,  "name": "egt1", "title": "EGT 1", "dev": "spi2", "gpio": 10, "kind": "MAX31856K", "spiMode": 1, "r0": 1.0, "r0Offset": 0 },
    { "ch": 1,  "name": "egt2", "title": "EGT 2", "dev": "spi2", "gpio": 14, "kind": "MAX31856K", "spiMode": 1, "r0": 1.0, "r0Offset": 0 },
    { "ch": 2,  "name": "egt3", "title": "EGT 3", "dev": "spi2", "gpio": 4,  "kind": "MAX31856K", "spiMode": 1, "r0": 1.0, "r0Offset": 0 },
    { "ch": 3,  "name": "egt4", "title": "EGT 4", "dev": "spi2", "gpio": 5,  "kind": "MAX31856K", "spiMode": 1, "r0": 1.0, "r0Offset": 0 },
    { "ch": 4,  "name": "cht2", "title": "CHT 2", "dev": "spi2", "gpio": 6,  "kind": "MAX31856K", "spiMode": 1, "r0": 1.0, "r0Offset": 0 },
    { "ch": 5,  "name": "cht3", "title": "CHT 3", "dev": "spi2", "gpio": 7,  "kind": "MAX31856K", "spiMode": 1, "r0": 1.0, "r0Offset": 0 },
    { "ch": 6,  "name": "cht1", "title": "CHT 1", "dev": "spi3", "gpio": 39, "kind": "MAX31856K", "spiMode": 1, "r0": 1.0, "r0Offset": 0 },
    { "ch": 7,  "name": "cht4", "title": "CHT 4", "dev": "spi3", "gpio": 38, "kind": "MAX31856K", "spiMode": 1, "r0": 1.0, "r0Offset": 0 },
    { "ch": 8,  "name": "outsidetemperature", "title": "OAT", "dev": "spi3", "gpio": 1, "kind": "MAX31856K", "spiMode": 1, "r0": 1.0, "r0Offset": 0 },
    { "ch": 9,  "name": "tcspare1", "dev": "spi3", "gpio": 2,  "kind": "MAX31856K", "spiMode": 1, "r0": 1.0, "enabled": false },
    { "ch": 10, "name": "tcspare2", "dev": "spi3", "gpio": 47, "kind": "MAX31856K", "spiMode": 1, "r0": 1.0, "enabled": false },
    { "ch": 11, "name": "tcspare3", "dev": "spi3", "gpio": 21, "kind": "MAX31856K", "spiMode": 1, "r0": 1.0, "enabled": false }
  ],
  "adc": [
    { "ch": 18, "name": "batteryvoltage", "title": "Battery voltage", "kind": "ADS1115", "dev": "i2c0", "addr": "0x48",
      "channel": 2, "gain_mv": 4096, "dr_sps": 8, "r0": 11.0, "r0Offset": 0, "value_type": "float", "average_level": 0 },
    { "ch": 19, "name": "sensor5v", "title": "Sensor 5V", "kind": "ADS1115", "dev": "i2c0", "addr": "0x48",
      "channel": 3, "gain_mv": 4096, "dr_sps": 8, "r0": 2.0, "r0Offset": 0, "value_type": "float", "average_level": 0 }
  ],
  "rpm": { "ch": 32, "name": "enginerpm", "title": "RPM", "kind": "pcnt", "gpio": 15, "edge": "falling", "ppr": 4,
           "window_ms": 250, "alpha": 0.2, "mindelta": 5, "maxgap_ms": 3000, "glitch_ns": 1000 },
  "discretes": [
    { "ch": 40, "name": "gearnose",  "title": "Nose gear",  "kind": "GPIO", "gpio": 16, "activeLow": true },
    { "ch": 41, "name": "gearleft",  "title": "Left gear",  "kind": "GPIO", "gpio": 17, "activeLow": true },
    { "ch": 42, "name": "gearright", "title": "Right gear", "kind": "GPIO", "gpio": 18, "activeLow": true }
  ]
}
```

Oil pressure, oil temperature and ADS #2 are **not** in the default config. Their scaling
depends on the installed sensor and must be calibrated (see PCB.md §6.1). The defaults
contain only channels whose scaling is fixed by on-board resistors.

## 10. Config validation (`ems_config_parse`)

- **REQ-CFG-001** Unknown top-level or sensor fields are **ignored with a warning** (forward
  compatibility). A missing required field is an error.
- **REQ-CFG-002** **Pin allow-list:** {1, 2, 4–18, 21, 35–42, 47, 48}. Any other GPIO →
  `EMS_ERR_CONFIG` with a message naming the field (e.g. `thermocouples[3].gpio=19 forbidden`).
- **REQ-CFG-003** No GPIO may be used twice across buses, CS, RPM and discretes.
- **REQ-CFG-004** `ch` and `name` are unique. `ch` is in 0–63.
- **REQ-CFG-005** Enum fields (kind, dev, spiMode, gain_mv, dr_sps, edge, value_type,
  differential pair) only take the values listed in §9.2. ADS pairs: 0-1, 0-3, 1-3, 2-3.
- **REQ-CFG-006** `r0` is required for TC and ADC (deviation D4).
- **REQ-CFG-007** A TC's `dev` must reference a defined SPI bus. A bus with any MAX31856
  must have `mosi ≥ 0`.
- **REQ-CFG-008** A rejected config never partially applies. It is all or nothing, then
  the embedded fallback (§8).

## 11. `sdkconfig.defaults` (minimum)

```
CONFIG_IDF_TARGET="esp32s3"
CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y
CONFIG_PARTITION_TABLE_CUSTOM=y
CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.csv"
CONFIG_ESP_CONSOLE_UART_DEFAULT=y
CONFIG_ESP_CONSOLE_SECONDARY_NONE=y          # keep logs OFF the USB-Serial-JTAG data port
CONFIG_ESP_TASK_WDT_EN=y
CONFIG_ESP_TASK_WDT_TIMEOUT_S=5
CONFIG_ESP_TASK_WDT_PANIC=y
CONFIG_ESP_BROWNOUT_DET=y
CONFIG_ESP_SYSTEM_PANIC_PRINT_REBOOT=y
CONFIG_FREERTOS_HZ=1000
CONFIG_COMPILER_OPTIMIZATION_SIZE=y
CONFIG_COMPILER_STACK_CHECK_MODE_STRONG=y
CONFIG_BT_ENABLED=n                          # WP08 turns on NimBLE
```

## 12. `partitions.csv`

```
# Name,   Type, SubType, Offset,  Size
nvs,      data, nvs,     0x9000,  0x6000
otadata,  data, ota,     0xf000,  0x2000
phy_init, data, phy,     0x11000, 0x1000
ota_0,    app,  ota_0,   0x20000, 0x300000
ota_1,    app,  ota_1,   ,        0x300000
storage,  data, littlefs,,        0x100000
```

The image for `storage` is built from `config/` with `littlefs_create_partition_image(storage
../config FLASH_IN_PROJECT)`.

## 13. Makefile and CI

| Target | Action |
|---|---|
| `build` | `idf.py set-target esp32s3 && idf.py build` (skip set-target if already set) |
| `test` | `cmake -S test/host -B build-host -DCMAKE_BUILD_TYPE=Debug && cmake --build build-host && ctest --test-dir build-host --output-on-failure` |
| `test-asan` | the same with `-fsanitize=address,undefined` |
| `fmt` / `fmt-check` | clang-format in place / `--dry-run -Werror` |
| `check-core` | the REQ-GEN-001 grep |
| `ci` | `fmt-check check-core test-asan build` |
| `flash`, `monitor` | `idf.py -p $(PORT) flash` / `monitor` |

The CI workflow (`.github/workflows/ci.yml`) runs on push and PR. Job 1 is ubuntu-latest:
`make fmt-check check-core test-asan`. Job 2 uses container `espressif/idf:release-v5.4`:
`make build`, then uploads `build/rb-ems-esp32.bin`, `build/bootloader/bootloader.bin`,
`build/partition_table/partition-table.bin` and `build/storage.bin` as artifacts.

## 14. Coding standard

- Host tests compile with `-Wall -Wextra -Werror -Wshadow -Wconversion`. Firmware compiles
  with IDF defaults + `-Werror`.
- Fixed-width integers. `bool` from `<stdbool.h>`. No VLAs. No recursion.
- Floats: `float` in the store and on the wire, `double` inside decoders (matches Go `float64`).
- Every public function is documented in its header (one-line purpose, units, errors).
- Comments in English. Italian comments ported from rb-ems-go may stay.
