# WP05: Thermocouples, bank B (SPI3, 6 channels) [S4]

**Issue title:** `Thermocouples: bank B on SPI3 + bank fault isolation`
**Priority:** S4 · **Depends on:** WP01 (the generic bank driver)

## Requirement

The EMS must read the second bank of 6 thermocouples (CHT 1, CHT 4, OAT, 3 spares) on SPI3,
**fully independent** of bank A. A fault on one bank's wiring or chips must never stop the
other bank. That keeps a temperature from every cylinder after a single harness fault.

No new driver code is expected: WP01's driver is generic. This WP verifies, hardens and
tests the two-bank operation.

## Acceptance criteria

- **AC1** With both banks configured, two independent tasks run (`tc_a` on SPI2, `tc_b` on
  SPI3), each with its own SPI host, devices and CS pins. There is no shared lock between them.
- **AC2** In a host test of two bank cycles, where every transfer on bank B fails, bank A's
  6 channels are published OK in the same period.
- **AC3** A bank B cycle in which every sensor times out or fails finishes within
  6 × (max transaction time + 20 ms), so bank B's task never trips the TWDT.
- **AC4** Disabled spares (`tcspare1-3`, `enabled:false`) are never read and are reported
  NOT_CONFIGURED: absent from `d` and from `f`.
- **AC5 [HW]** With bank B MISO shorted to GND (or SCLK disconnected), bank B channels go
  FAULT within 2 s, and bank A keeps updating at 1 Hz, with values unchanged within ±1 °C.
- **AC6 [HW]** With 12 probes in one ice bath, all 12 read within ±2 °C after warm-up.
- **AC7 [HW]** Both bank cycle times are ≤ 1000 ms with all 9 enabled sensors.
- Always: payload keys per config (`cht1`, `cht4`, `outsidetemperature`).

## Safety assessment

- Failure effect without isolation: loss of all temperatures (**hazardous**). With
  isolation: loss of one bank (**major**), detected by FAULT → alerts.
- Touches decoding / framing: **no** (reuses WP01).

## Detailed requirements

- **REQ-TC-040** `ems_tc` creates the task per SPI bus from config (REQ-TC-030). It is
  verified here with both buses: SPI2_HOST for `spi2`, SPI3_HOST for `spi3`.
- **REQ-TC-041** Bank B uses the GPIO matrix (pins 42/41/40). `spi_bus_config_t.flags`
  shall not demand IOMUX for SPI3.
- **REQ-TC-042** A spare is enabled by setting `enabled:true` in the config. That needs no
  firmware change.
- **REQ-TC-043** The DevKitC-1 **v1.1** variant (RGB LED on GPIO 38) is handled by config
  only (CS-B2 → GPIO 48). Document it in README "Board variants".

## Tests (host)

| Test | AC |
|---|---|
| two `ems_tc_bank_cycle` calls with independent fakes; bank B fake always BUS → bank A all OK, bank B all FAULT | AC2 |
| bank B fake that sleeps the maximum per xfer via the fake clock → total cycle time computed ≤ bound | AC3 |
| config with spares disabled → spares never xfer'd; store marks them NOT_CONFIGURED; USB snapshot omits them | AC4 |

## Hardware check [HW]

Rev P/A with 12 MAX31856. Short bank B MISO to GND with a jumper during operation → AC5. Ice
bath → AC6. Log timestamps → AC7.

## Process

- [ ] Requirement · [ ] Architecture · [ ] Implementation · [ ] Automation test ·
  [ ] Hardware check · [ ] Deploy
