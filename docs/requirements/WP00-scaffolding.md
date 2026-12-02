# WP00: Project scaffolding, config and process

**Issue title:** `Scaffolding: ESP-IDF project, config loader, host tests, CI`
**Priority:** foundation · **Depends on:** — · **Label:** enhancement

## Requirement

The project needs a buildable ESP-IDF skeleton for the ESP32-S3 that follows the RB-04
development process. It loads and validates the JSON sensor configuration, and its pure-C
core is unit-tested on a dev box without hardware. Who needs it: every later work package
and the certification evidence trail.

## Acceptance criteria

- **AC1** `make build` produces `rb-ems-esp32.bin` for `esp32s3` with ESP-IDF v5.4.
- **AC2** `make test` builds `ems_core` and the host tests with no ESP-IDF installed, and all
  tests pass.
- **AC3** The shipped `config/ems.json` parses and validates with no error.
- **AC4** A config that uses a forbidden GPIO (each of 0, 3, 19, 20, 26–34, 43, 44, 45, 46)
  is rejected, and the error names the field and the pin.
- **AC5** A config with a duplicate GPIO, a duplicate `ch` or a duplicate `name` is rejected.
- **AC6** A config with a missing `r0` on a TC or ADC sensor is rejected (D4).
- **AC7** An invalid `/cfg/ems.json` makes the firmware fall back to the embedded default
  and set `cfgErr`. It does not crash. **[HW]** for the boot path; host test for the
  parse decision.
- **AC8** `make check-core` fails if any file under `components/ems_core` includes an
  IDF/FreeRTOS header.
- **AC9** CI runs `make ci` on every push and publishes the firmware artifacts.
- **AC10** Nothing is written to the USB-Serial-JTAG port at runtime. Logs appear on UART0
  only. **[HW]**
- Always: no RB-01 payload key, alert title or protocol field is introduced in this WP.

## Safety assessment

- Failure effect: **minor**. A broken config loader would leave the EMS with no readings,
  which RB-01 shows as no data. That is detected (no data, `cfgErr` in the heartbeat from WP02).
- Touches sensor decoding, scaling or framing: **no**.

## Architecture

Implements 00-architecture.md §2 (layout), §3 (layering), §4.1 (types), §4.7 + §9 + §10
(config), §5 (store), §7–§8 (logging, boot), §11–§14 (sdkconfig, partitions, Makefile,
CI, style). Copies from `../rb-ems-go`: `docs/development-process.md` (adapted: module
names, `make ci`, "Pi 5" → "ESP32-S3 board"), `.github/ISSUE_TEMPLATE/requirement.md`,
`LICENSE`, and the README licence section.

## Detailed requirements

- **REQ-GEN-100** Create the exact tree of 00-architecture.md §2. Components without code
  yet contain a `CMakeLists.txt` and an empty header, so the project builds.
- **REQ-GEN-101** `components/ems_core/CMakeLists.txt` works in two modes. When
  `ESP_PLATFORM` is defined it calls `idf_component_register(... REQUIRES json)`. Otherwise
  it builds a plain static library linked against the FetchContent cJSON.
- **REQ-CFG-100** Implement `ems_config_parse()` with every rule of §10. Error messages use
  the format `<path>: <problem>` (e.g. `adc[1].gain_mv: 3000 not in {6144,4096,2048,1024,512,256}`).
- **REQ-CFG-101** Apply the defaults of §9 for every optional field. A disabled sensor is
  parsed and validated, but marked `enabled=false`.
- **REQ-CFG-102** `main/CMakeLists.txt` embeds `config/ems.json` (`EMBED_TXTFILES`) as the
  fallback.
- **REQ-CFG-103** Mount LittleFS (`joltwallet/littlefs`, partition label `storage`, base
  `/cfg`, `format_if_mount_failed = false`). If the mount fails, use the fallback and set `cfgErr`.
- **REQ-STO-100** Implement `ems_store` per §5 (REQ-STO-001…004). The staleness check
  uses `esp_timer_get_time()`. It is unit-tested in `ems_core` via an `ems_store_core.c`
  that holds the table logic with an injected clock. The IDF component only adds the mutex.
- **REQ-GEN-102** `app_main` follows §8, logs the parsed config summary (counts per kind,
  enabled links), and starts the `status` task (LED: solid when `cfgErr`, slow blink
  otherwise; GPIO 48 plain GPIO toggle; WS2812 support is optional).
- **REQ-GEN-103** `version.txt` is read at build time into `EMS_FW_VERSION`
  (`add_compile_definitions`), and the git short hash goes into `EMS_FW_BUILD` (IDF
  `esp_app_desc` is fine).
- **REQ-GEN-104** Add `tools/udev/99-rb-ems.rules` with the rule from link-protocol.md §6
  (for the RB-01 side, used in WP02B).

## Tests (host, `test/host/test_config.c`, `test_store.c`)

| Test | AC |
|---|---|
| shipped `config/ems.json` parses; counts: 12 TC (9 enabled), 2 ADC, RPM present, 3 discretes | AC3 |
| table-driven: each forbidden pin on each pin field → error naming field and pin | AC4 |
| duplicate gpio (CS = RPM pin), duplicate ch, duplicate name → error | AC5 |
| missing r0 (tc and adc) → error | AC6 |
| invalid JSON / truncated file → error, output struct untouched (all-or-nothing) | AC7 |
| defaults applied: gain 6144, dr 128, alpha 0.2, ppr 4, debounce 3, title = name | REQ-CFG-101 |
| alpha 1.5 → clamped to 1.0; alpha −1 → 0.0 | REQ-CFG-101 |
| unknown field → accepted (warning count incremented) | REQ-CFG-001 |
| MAX31856 on a bus with mosi −1 → error | REQ-CFG-007 |
| store: publish sets dirty for all consumers; take_dirty clears only that consumer | REQ-STO-001/002 |
| store: entry older than 3 × period → reported FAULT | REQ-STO-004 |

## Hardware check [HW]

On an ESP32-S3-DevKitC-1 (N8 or N8R8):
1. Flash through the "UART" port. The boot banner shows the version, and the config summary
   shows 9 TC, 2 ADC, RPM, 3 discretes.
2. Erase `storage` (`idf.py erase-region`): the firmware boots on the embedded config and
   the LED is solid.
3. Open the native "USB" port with `cat`: **no bytes** after boot (only ROM boot messages
   may appear during reset).

## Out of scope

Any sensor reading or any link: those come in later WPs.

## Process

- [ ] Requirement (issue) · [ ] Architecture · [ ] Implementation · [ ] Automation test ·
  [ ] Hardware check (above) · [ ] Deploy (n/a)
