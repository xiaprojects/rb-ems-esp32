# WP09: Hardening, firmware update and release

**Issue title:** `Hardening: rollback, update over USB from RB-01, diagnostics, release 1.0`
**Priority:** after S1–S6 and L1–L3 · **Depends on:** all previous WPs

## Requirement

Before flight evaluation, the node must update safely from RB-01 over the existing USB cable,
roll back automatically from a bad image, expose its health for maintenance, and be released
under the RB-04 process with a traceable version.

## Acceptance criteria

- **AC1** Bootloader app rollback is enabled. A new image is marked valid only after 60 s in
  which every created task has fed the TWDT and the config loaded without `cfgErr`.
  Otherwise the next reset rolls back.
- **AC2** RB-01 updates the node over USB with a script that stops `ems-link`, flashes with
  `esptool` through the native USB (USB-Serial-JTAG auto-reset into download mode),
  verifies, and restarts `ems-link`. No button press is needed.
- **AC3** The heartbeat gains the fields `rst` (last reset reason, string) and `wdt`
  (TWDT/brown-out resets since boot of this image, from NVS). These are protocol-compatible
  additions: the bridge ignores unknown fields. Update link-protocol.md §3 and the golden
  vector.
- **AC4** Status LED: slow blink (1 Hz) = ≥ 1 link healthy. Fast blink (5 Hz) = no link
  healthy. Solid = `cfgErr`. Double blink = any channel FAULT.
- **AC5** Stack high-water marks for every task are logged on UART0 every 60 s. A watermark
  below 512 bytes logs a warning. Free heap is logged too.
- **AC6** `make ci` + a release checklist: `version.txt` bumped, tag `v<version>`, GitHub
  release with the 4 binaries + SHA-256 + the closed issues, as in rb-ems-go §5 Deploy.
- **AC7 [HW]** Flash a deliberately broken image (one task never feeds the WDT) via the AC2
  script → the node rolls back to the previous image within 2 min. Record it on the issue.
- **AC8 [HW]** Environmental smoke tests on Rev A: −20 °C / +70 °C chamber for 1 h each,
  vibration per the agreed profile, ignition-noise EMI on the engine run, with no resets and
  readings within tolerance. The DO-160 subset is to be agreed with the authority.

## Safety assessment

- Failure effects: a bad update leaves the EMS dead (mitigated: rollback + update script
  verification), or a wrong LED indication (minor).
- Failure effect: **major** (update path). Touches decoding: **no**.

## Detailed requirements

- **REQ-SYS-001** `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`. In `app_main`, if the state is
  `ESP_OTA_IMG_PENDING_VERIFY`, start a 60 s validation timer that calls
  `esp_ota_mark_app_valid_cancel_rollback()` only if all health conditions hold.
  Otherwise call `esp_ota_mark_app_invalid_rollback_and_reboot()`.
- **REQ-SYS-002** The update script lives in rb-ems-go `link/flash-node.sh` (that repo's
  issue). It takes the firmware tarball from the rb-ems-esp32 GitHub release, checks the
  SHA-256, runs `systemctl stop ems-link`,
  `esptool.py --chip esp32s3 -p /dev/rb-ems write_flash @flash_args` (writing into the
  inactive OTA slot and otadata, as produced by `idf.py build`), then
  `systemctl start ems-link`.
- **REQ-SYS-003** NVS namespace `ems`, key `wdt_resets` (u32), incremented at boot when the
  reset reason is TASK_WDT / INT_WDT / BROWNOUT, and reset to 0 when a new image is marked valid.
- **REQ-SYS-004** No WiFi OTA in this WP (future).

## Tests (host)

| Test | AC |
|---|---|
| validation decision function (`ems_sys_image_ok(tasks_fed_mask, expected_mask, cfg_err)`) | AC1 |
| heartbeat encoder with `rst`/`wdt`: new golden vector (compute it and record it in link-protocol.md) | AC3 |
| LED pattern selector (`ems_led_pattern(any_healthy, cfg_err, any_fault)`) truth table | AC4 |

## Process

- [ ] Requirement · [ ] Architecture · [ ] Implementation · [ ] Automation test ·
  [ ] Hardware check · [ ] Deploy (release 1.0)
