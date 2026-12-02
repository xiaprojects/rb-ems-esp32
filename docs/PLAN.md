# rb-ems-esp32: implementation plan

ESP32-S3 sensor node for the RB-04 Engine Monitoring System. It reads K-type
thermocouples, ADCs, RPM and discretes and delivers them to RB-01 with the same data
model as the Raspberry Pi 5 daemons in `../rb-ems-go`.

Companion documents:
- [PCB.md](PCB.md): how to connect every chip, prototype wiring, PCB design rules.
- [link-protocol.md](link-protocol.md): USB / WiFi / BLE interface to RB-01.

Status: **accepted hypothesis (2026-12-02)**. The owner said to proceed with the
assumptions in §7. Each phase becomes a GitHub issue under the development process, and
every hardware choice is confirmed on the bench before it is frozen.

---

## 1. Requirements by priority

### Sensors (built in this order; each step alone gives a usable subset)

| Prio | Function | Qty | Interface | Chip |
|---|---|---|---|---|
| S1 | K-type thermocouples, **bank A** | 6 | SPI2 (FSPI) | MAX31856 (PCB) / MAX31855K or MAX31856 (breakouts) |
| S2 | ADC #1 | 1 chip (4 ch) | I2C0, addr 0x48 | ADS1115 |
| S3 | RPM | 1 | PCNT (pulse counter) | H11L1 opto front-end |
| S4 | K-type thermocouples, **bank B** | 6 | SPI3 | MAX31856 |
| S5 | ADC #2 | 1 chip (4 ch) | I2C0, addr 0x49 (same bus) | ADS1115 |
| S6 | On/off discretes | 3 | GPIO inputs | clamp / opto front-end |

### Links to RB-01 (implemented and preferred in this order)

| Prio | Link | Choice |
|---|---|---|
| L1 | **Wired** | **USB only** (decision 2026-12-02): ESP32-S3 native USB → Pi 5, CDC-ACM `/dev/rb-ems`, JSON lines + CRC-16. See [link-protocol.md §1](link-protocol.md#1-link-priority) |
| L2 | **WiFi** | STA, HTTP `POST /setEMS` + `/alert` (rb-ems-go contract) |
| L3 | **BLE** | GATT notify, 8-byte binary value frames |
| — | CAN | future option, not in scope (GPIO 35/36/37 kept free for it) |

Runtime: USB always transmits while the host is connected. WiFi takes over when USB is
unhealthy, and BLE takes over when both are unhealthy (`linkMode: "failover"`).

**Installation assumption:** the node is mounted in the panel near RB-01, and the USB cable
(≤ 1.5 m, locking connector on the node) never runs through the engine bay.

## 2. Module choice

- **Recommended: ESP32-S3 module without octal PSRAM, with 3.3 V flash** (WROOM-1-N8 /
  -N16, or -N8R2). On these modules GPIO 35/36/37 are free 3.3 V pins, kept as spares for a
  future CAN link. The current pin map does not use them, so an R8 (octal) DevKitC also
  works for the prototype.
- Prototype: **ESP32-S3-DevKitC-1-N8**. Flight (Rev B): WROOM-1-N8/N16 soldered on the
  board, or WROOM-1U (external antenna) in a metal enclosure.
- No PSRAM is needed: 12 sensors at 1 Hz fit easily in 512 KB SRAM.

### Pins that are never used

| GPIO | Reason |
|---|---|
| 0, 3, 45, 46 | Strapping pins (GPIO0 only as BOOT button) |
| 19, 20 | Native USB D−/D+: **the wired data link to RB-01** (and flashing) |
| 26–32 | Internal SPI flash |
| 33, 34 | Not exposed on WROOM-1 |
| 43, 44 | UART0 TX/RX: console and logs (USB carries data only) |

**Available: 27 pins** (1, 2, 4–18, 21, 35–42, 47, 48). **24 are used.** The status LED goes
on GPIO 48. **GPIO 35/36/37 are spares** (non-octal modules only), reserved for a future CAN link.

## 3. Pin assignment

### Design decisions

1. **Two independent SPI buses, one per bank of 6.** A shorted MISO or a dead chip on one
   bank cannot take down the other. The first 6 probes are the minimum EMS.
2. **Direct GPIO chip-selects, no 74HC138/154 decoder.** A decoder would be a single point
   of failure for all 12 probes. Firmware drives CS manually under a bus lock, as rb-ems-go
   does (`gpio>0`).
3. **SPI2 on its native IO_MUX pins (11/12/13).** SPI3 uses the GPIO matrix, which is fine
   at ≤ 5 MHz.
4. **Both ADS1115 on one I2C bus** (0x48 ADDR→GND, 0x49 ADDR→VDD), as in rb-ems-go. The
   ALERT/RDY pins are not wired, and conversion is polled.
5. **RPM on the PCNT hardware counter** with its glitch filter, not one interrupt per pulse.
6. **Wired link on native USB (GPIO 19/20).** It costs no user GPIO. The ESP-IDF console
   moves to UART0, so the USB port carries protocol data only.
7. **Physical grouping:** bank A, I2C, RPM and discretes on the left header (J1). Bank B on
   the right (J3).

### Pin map

| Prio | Signal | GPIO | DevKitC-1 pin | Notes |
|---|---|---|---|---|
| S1 | SPI2 SCLK (bank A) | **12** | J1-18 | IO_MUX FSPICLK |
| S1 | SPI2 MOSI (bank A) | **11** | J1-17 | IO_MUX FSPID |
| S1 | SPI2 MISO (bank A) | **13** | J1-19 | IO_MUX FSPIQ |
| S1 | CS TC-A1 … A6 | **10, 14, 4, 5, 6, 7** | J1-16, 20, 4, 5, 6, 7 | 10 kΩ pull-up each |
| S2 | I2C0 SDA / SCL | **8 / 9** | J1-12 / J1-15 | 4.7 kΩ pull-ups |
| S3 | RPM in | **15** | J1-8 | PCNT unit 0 |
| S4 | SPI3 SCLK / MOSI / MISO (bank B) | **42 / 41 / 40** | J3-6 / 7 / 8 | GPIO matrix (JTAG pins, JTAG unused) |
| S4 | CS TC-B1 … B6 | **39, 38, 1, 2, 47, 21** | J3-9, 10, 4, 5, 17, 18 | CS-B2 ↔ 48 on DevKitC v1.1 |
| S5 | ADS1115 #2 | (8 / 9) | | ADDR → VDD |
| S6 | Discrete 1 / 2 / 3 | **16 / 17 / 18** | J1-9 / 10 / 11 | active low by default |
| — | Spare (future CAN TX / RX / silent) | 37 / 36 / 35 | J3-11 / 12 / 13 | non-octal modules only, test pads |
| — | Status LED | **48** | J3-16 | on-board WS2812 on DevKitC v1.0 |
| L1 | USB D− / D+ (wired link to RB-01) | **19 / 20** | USB connector | USB-Serial-JTAG, data protocol + flashing |
| — | UART0 TX / RX | 43 / 44 | J3-2 / J3-3 | console / logs |

Wiring, front-ends and connectors: [PCB.md](PCB.md).

### Probe allocation (config-driven)

Bank A alone is a usable EMS for a 4-cylinder engine. The cylinders are spread across
both banks:

| Bank A (SPI2), ch 0–5 | Bank B (SPI3), ch 6–11 |
|---|---|
| egt1, egt2, egt3, egt4, cht2, cht3 | cht1, cht4, outsidetemperature, tcspare1–3 |

The full channel table (ch → name, used by BLE) is in
[link-protocol.md §2](link-protocol.md#2-channel-table).

## 4. Electrical summary

Details and values are in [PCB.md](PCB.md).

- Input **9–32 V** → fuse → reverse-polarity FET → TVS SMBJ33A → LC filter →
  **LMR36006 buck 5 V** → **1 A LDO 3.3 V**. USB VBUS is OR-ed with a diode for bench power.
- **12× MAX31856** with ferrite + 10 nF differential filter + ESD. Each bank is an
  isothermal zone next to its DB-15 connector (cold junction).
- **ADS1115 at 3.3 V.** Every input goes through a divider/pull-up footprint +
  1 kΩ + 100 nF + clamp, and stays ≤ 3.3 V. On-board battery divider (×1/11) and
  +5V_SENSOR excitation and monitor.
- **RPM:** H11L1 Schmitt opto. Selectable series resistors (pickup / 12 V tach / magneto
  P-lead). Must never load the P-lead.
- **Discretes:** 4.7 kΩ + clamp + RC, jumper for pull-up/pull-down, safe to +32 V.
- **USB link:** locking JST-GH 4-pin connector, common-mode choke + USBLC6 ESD on D+/D−,
  optional ADuM3160 isolator footprint. The node is powered from the aircraft bus. VBUS is
  OR-ed in only as bench power.

## 5. Firmware architecture

```
                 ┌──────────── ems_config (LittleFS /ems.json, cJSON, pin allow-list) ────────────┐
                 ▼                ▼               ▼               ▼                ▼
         tc_task[bank A]   tc_task[bank B]    adc_task        rpm_task       discrete_task
          SPI2, 1 Hz        SPI3, 1 Hz        I2C0, 1 Hz     PCNT 250 ms     GPIO 20 ms debounce
                 └──────┬─────────┴───────────────┴───────────────┴────────────────┘
                        ▼  ems_store: per channel {value, status, seq, timestamp}, mutex
                 link_manager (health, linkMode)
                 ├── link_usb   (prio L1, wired)  JSON lines + CRC-16 on USB-Serial-JTAG, heartbeat
                 ├── link_wifi  (prio L2)         POST /setEMS + RBAlertTracker → /alert
                 └── link_ble   (prio L3)         GATT notify, batched binary frames
```

- **One task per bus.** A stalled bank, I2C, USB or HTTP never blocks the others. Every
  task feeds the **task watchdog**. The brown-out detector is on.
- **Thermocouples:** one `spi_device` per (bus, SPI mode) with `spics_io_num = -1`, and CS
  toggled manually inside `spi_device_acquire_bus()`, like rb-ems-go `SpiBus.doManual`.
  This also lifts IDF's 6/3 hardware-CS limit.
- **MAX31856 (decision §7.3):** configure CR0 (continuous) and CR1 (type) **once at boot**,
  then read only the temperature registers each cycle. **Read back CR0/CR1 every cycle**
  and reconfigure the chip and log it if they differ (chip brown-out/reset). The decode
  math (19-bit, 0.0078125 °C/LSB) and the not-responding checks stay identical to rb-ems-go.
- **Decoders** (`ems_decode`) are pure C ports of `decodeMAX31855`, the MAX31856 decode and
  `ads1115Gain/DataRate/Mux*`. They are host-testable.
- **ADS1115:** IDF `i2c_master`, single-shot, OS-bit poll with deadline, `average_level`,
  differential pairs 0-1/0-3/1-3/2-3. Same semantics as `adc/adc.go`.
- **RPM:** PCNT with glitch filter. Every 250 ms: `rawRPM = pulses / window_s * 60 / ppr`,
  then EMA α 0.2. Defaults match `rpm/rpm.go`. USB sends every window. WiFi keeps the
  mindelta 5 / maxgap 3 s rule.
- **Discretes (decision §7.4):** sample every 20 ms, debounce over 3 samples, send on
  change **plus a periodic resend** (USB full snapshot 1 Hz, WiFi every maxgap 5 s), so a restarted
  RB-01 learns the state.
- **USB link:** `usb_serial_jtag` driver with non-blocking writes. If the host stops
  reading, the TX buffer fills and lines are **dropped** (counted), never blocking.
  `usb_serial_jtag_is_connected()` + the RB-01 heartbeat give link health. A line every
  250 ms with the changed values, a full snapshot every 1 s, and a heartbeat at 1 Hz
  (link-protocol.md §3). `CONFIG_ESP_CONSOLE_UART_DEFAULT`: logs go to UART0, never to USB.
- **Alerts:** on USB/BLE the node sends status FAULT per channel, and the RB-01 bridge runs
  `alert.go`. On WiFi the node runs the ported `RBAlertTracker` itself. RB-01 sees the
  same `/alert` behaviour either way.
- **OTA:** two app partitions. First over USB, later over WiFi from RB-01. The version
  follows rb-ems-go `ota/ems.version`.

### Config sketch (`config/ems.json`)

```json
{
  "url": "http://192.168.10.1/setEMS",
  "alertUrl": "http://192.168.10.1/alert",
  "alertAfterFailures": 5,
  "linkMode": "failover",
  "usb":  { "enabled": true, "nodeId": 4, "hbTimeout_ms": 2000 },
  "wifi": { "enabled": true, "ssid": "RB-01", "psk": "" },
  "ble":  { "enabled": true },
  "spi": [
    { "dev": "spi2", "sclk": 12, "mosi": 11, "miso": 13, "busSpeed": 2000000 },
    { "dev": "spi3", "sclk": 42, "mosi": 41, "miso": 40, "busSpeed": 2000000 }
  ],
  "i2c": [ { "dev": "i2c0", "sda": 8, "scl": 9, "speed": 400000 } ],
  "thermocouples": [
    { "ch": 0, "name": "egt1", "title": "EGT 1", "dev": "spi2", "gpio": 10, "kind": "MAX31856K", "spiMode": 1, "r0": 1, "r0Offset": 0 },
    { "ch": 6, "name": "cht1", "title": "CHT 1", "dev": "spi3", "gpio": 39, "kind": "MAX31856K", "spiMode": 1, "r0": 1, "r0Offset": 0 }
  ],
  "adc": [
    { "ch": 18, "name": "batteryvoltage", "title": "Battery voltage", "kind": "ADS1115", "dev": "i2c0", "addr": "0x48",
      "channel": 2, "gain_mv": 4096, "dr_sps": 8, "r0": 11.0, "r0Offset": 0, "value_type": "float", "average_level": 0 }
  ],
  "rpm": { "ch": 32, "name": "enginerpm", "kind": "pcnt", "gpio": 15, "edge": "falling", "ppr": 4,
           "window_ms": 250, "alpha": 0.2, "mindelta": 5, "maxgap_ms": 3000, "glitch_ns": 1000 },
  "discretes": [
    { "ch": 40, "name": "gearnose", "title": "Nose gear", "kind": "GPIO", "gpio": 16, "activeLow": true }
  ]
}
```

## 6. Phases

> **Implementation work packages:** [requirements/](requirements/README.md) turns these
> phases into implementable WPs (WP00–WP09 + WP02B for the RB-01 bridge). The WP numbering
> differs slightly: ADS1115 #2 is folded into WP03.

Each phase is **one GitHub issue** (requirement, acceptance criteria, safety assessment,
architecture, process checklist). It is delivered as architecture → implementation →
tests commits, each green on `make ci`, followed by a bench hardware check.

The sensor priorities (S1–S6) are kept in order. The wired link (L1) is pulled in right
after S1, so the first end-to-end delivery to RB-01 is the minimum EMS.

| Phase | Content | Prio |
|---|---|---|
| 0 | Scaffolding, process, config, USB-CDC JSON | — |
| 1 | Thermocouples bank A | S1 |
| 2 | **USB link + RB-01 bridge** ★ first end-to-end MVP | L1 |
| 3 | ADS1115 #1 | S2 |
| 4 | RPM | S3 |
| 5 | Thermocouples bank B | S4 |
| 6 | ADS1115 #2 | S5 |
| 7 | Discretes | S6 |
| 8 | WiFi link + failover | L2 |
| 9 | BLE link | L3 |
| 10 | PCB Rev A/B, OTA, hardening, release | — |

### Phase 0: scaffolding and process
- ESP-IDF project, `components/` layout, partitions (nvs, otadata, ota_0, ota_1, littlefs),
  `sdkconfig.defaults` (TWDT, brown-out, USB-Serial-JTAG console).
- Copy `development-process.md`, the issue template, the AGPL header, `LICENSE` and
  `README.md` from rb-ems-go.
- `Makefile` (`build`, `test`, `fmt-check`, `ci`, `flash`, `monitor`), `.clang-format`, and
  GitHub Actions with the `espressif/idf` container (host tests + esp32s3 build, `.bin` artifact).
- `ems_config` with the pin allow-list. `ems_store`. `link_usb` JSON lines.
- **AC:** the shipped config parses. A forbidden pin (0, 3, 19, 20, 26–34, 43–46) is rejected
  with a log line. The firmware runs with no link connected.

### Phase 1: thermocouples bank A (SPI2) [S1]
- `ems_decode` MAX31855 + MAX31856, host tests with the **same datasheet vectors** as
  `../rb-ems-go/main/egt_test.go`. MAX31856 init-once + readback (§5).
- `ems_tc`: SPI2, manual CS 10/14/4/5/6/7, per-device mode, 1 Hz, scaling, FAULT status.
- **Hardware check (Rev P):** 6 probes, ice bath / boiling water / heat gun versus reference.
  Unplug one probe: status FAULT, the other 5 are unaffected (observed on USB JSON).

### Phase 2: USB link + RB-01 bridge [L1] ★
- `link_usb`: line encoder, CRC-16/CCITT-FALSE, heartbeat in both directions, non-blocking
  TX, connection detect. Host tests of the encoder, the CRC (known test vector
  `"123456789"` → `0x29B1`) and the parsing of host heartbeats against link-protocol.md §3.
- In `../rb-ems-go`: new module `link/` (`ems-link`): serial reader with CRC check and
  auto-reopen, `RBEMSPostData`, `alert.go` (added to `check-dup`), RB-01 heartbeat sender,
  systemd unit, udev rule `/dev/rb-ems`. Its own issue in that repo.
- **AC:** with the USB cable unplugged, sensing continues and the TX never blocks. After a
  re-plug, the bridge receives a full snapshot within 1 s of reopening. Lines with a bad CRC
  are dropped and counted, never applied.
- **Hardware check:** DevKitC-1 native USB port ↔ Pi 5. Values appear on the RB-01 EMS page.
  Unplug a probe: the alert is raised and ended through the bridge. Unplug and replug the
  cable 20 times, and reset the node during traffic: the bridge recovers every time without
  a restart.

### Phase 3: ADS1115 #1 (I2C0, 0x48) [S2]
- Port of the ADS1115 tables + host tests from `adc_test.go`. Single-ended and differential,
  averaging, timeout, FAULT on bus error.
- **Hardware check:** bench supply versus multimeter per channel and gain, and the divider
  scaling (battery ×1/11, oil pressure ×0.667).

### Phase 4: RPM (PCNT, GPIO15) [S3]
- PCNT + glitch filter, window/EMA. Host tests of the math ported from `rpm_test.go`.
- **Hardware check:** signal generator 10 Hz–1 kHz versus `f·60/ppr`, through the H11L1
  front-end. Then a ground run next to the existing tachometer.

### Phase 5: thermocouples bank B (SPI3) [S4]
- Config + second bus instance only.
- **AC:** bank B MISO shorted to GND → bank A still reports every cycle.

### Phase 6: ADS1115 #2 (0x49) [S5]
- Config only. **AC:** with 0x49 removed, 0x48 still reports and only the 0x49 channels FAULT.

### Phase 7: discretes (GPIO16/17/18) [S6]
- Debounce, `activeLow`, on change + periodic resend.
- **Hardware check:** one transition per press, no chatter. +32 V injected → pin ≤ 3.6 V.

### Phase 8: WiFi link [L2]
- `link_wifi` (STA, `esp_http_client` 1 s timeout), port of `RBAlertTracker` + tests
  from `alert_test.go`. `link_manager` failover.
- **AC:** unplug USB → values reach RB-01 over WiFi within 5 s. Plug USB back → WiFi stops posting.

### Phase 9: BLE link [L3]
- `link_ble` (NimBLE, GATT service per link-protocol.md §5) and the BLE reader in `ems-link`.
- **AC:** with USB and WiFi both down, RB-01 receives values over BLE within 10 s.
  WiFi + BLE coexistence is stable for 1 h.

### Phase 10: PCB, OTA, hardening, release
- PCB Rev A (carrier for DevKitC-1-N8), then Rev B (module on board), following [PCB.md](PCB.md).
- OTA, status LED states, version key.
- Re-evaluate a CAN link (link-protocol.md §7) if the node must move to the engine bay.
- Environmental tests (temperature, vibration, EMI). DO-160 subset to be agreed.

## 7. Decisions (accepted 2026-12-02, "proceed with assumptions")

Record each one on the issue of the phase it belongs to.

1. **Transport:** wired **USB only** for now (owner, 2026-12-02), then WiFi, then BLE.
   CAN is deferred and kept as a future option.
2. **Thermocouple chip:** MAX31856 on all 12 PCB channels. MAX31855K is supported for
   breakouts and existing rb-ems-go configs.
3. **MAX31856 init:** configure once at boot + readback check every cycle, instead of
   rb-ems-go's rewrite + 200 ms sleep per read. ⚠️ This changes the SPI framing sequence.
   The owner's approval must be written on the Phase 1 issue before the implementation is merged.
4. **Discretes keep-alive:** periodic resend in addition to on-change.
5. **DevKitC-1 revision:** v1.0 assumed (LED on 48). On v1.1, CS-B2 moves to 48 in the config.

## 8. Bill of materials

### Prototype (Rev P)

| Qty | Part |
|---|---|
| 1 | ESP32-S3-DevKitC-1-**N8** (no PSRAM) |
| 12 | MAX31856 breakout (3.3 V) + K-type probes (ungrounded EGT) |
| 2 | ADS1115 breakout (one strapped to 0x49) |
| 1 | USB-C ↔ USB-A cable (DevKitC native "USB" port ↔ Pi 5) |
| 1 | H11L1 + resistors (RPM), push-buttons (discretes), 10 kΩ/100 kΩ resistors |

### PCB (Rev A/B) main parts

| Qty | Part | Function |
|---|---|---|
| 1 | ESP32-S3-WROOM-1-N8 / -N16 (Rev B) | MCU |
| 12 | MAX31856MUD+ (TSSOP-14) | thermocouples |
| 2 | ADS1115IDGS (MSOP-10) | ADC |
| 1 | JST-GH 4-pin (SM04B-GHS-TB) + common-mode choke (DLW21SN) + USBLC6-2SC6, optional ADuM3160 | USB link |
| 1 | H11L1 | RPM opto |
| 1 | LMR36006 + AP7361C-33E | power |
| 1 | SMBJ33A, P-MOSFET 60 V, fuse | input protection |
| 2 + 2 | DB-15F (TC banks), Micro-Fit 3.0 2×6 (power/RPM/discretes, analog) | connectors |
