# WP04: Engine RPM on PCNT (GPIO 15) [S3]

**Issue title:** `RPM: PCNT pulse counter with EMA, port of rb-ems-go rpm`
**Priority:** S3 · **Depends on:** WP00 (WP07 consumes the send rule)

## Requirement

The EMS must measure engine RPM from a conditioned pulse signal on GPIO 15 using the ESP32-S3
hardware pulse counter, with no interrupt per pulse. The window, pulses-per-revolution and
EMA smoothing must match rb-ems-go `rpm/rpm.go`. The pilot needs a stable RPM indication
that updates at 4 Hz.

## Acceptance criteria

- **AC1** `raw_rpm = pulses / window_s × 60 / ppr`. For example, 10 pulses in a 50 ms window
  at ppr 4 = 3000 RPM.
- **AC2** EMA: the first sample initialises `ema = raw`. After that,
  `ema = α·raw + (1−α)·ema`. Published RPM = `(int)(ema + 0.5)`. For example, after 3000,
  the next window with 0 pulses at α 0.2 → 2400.
- **AC3** α is clamped to [0, 1]. With α = 1 the output follows raw. With α = 0 it stays
  frozen at the first value.
- **AC4** The pulse count per window is the difference of the PCNT accumulated count,
  computed with unsigned 32-bit wrap-safe arithmetic. No pulse is lost between windows
  (no clear-on-read race).
- **AC5** RPM is published every window (default 250 ms) as INT, status OK. If the PCNT
  initialisation fails, the channel is FAULT permanently and the reason is logged once.
- **AC6** WiFi send rule (`ems_rpm_should_send`, used by WP07): always send the first value.
  Then send when `|rpm − last_sent| ≥ mindelta` or `now − last_sent_ms ≥ maxgap_ms`. A
  failed send is not marked as sent. Sequence 1000, 1002, 1004, 1005, 1001, 2000, 0 with
  mindelta 5 → sends 1000, 1005, 2000, 0.
- **AC7 [HW]** Signal generator square wave at 10, 100, 500 and 1000 Hz with ppr 4 → steady
  RPM = f·15 within ±1 % (after the EMA settles), through the H11L1 front-end (falling edge).
- **AC8 [HW]** Ground run: within ±50 RPM of the aircraft's existing tachometer from idle to
  run-up.
- Always: payload key `enginerpm` (from config). No alert (rb-ems-go `rpm` raises none).

## Safety assessment

- Failure effects: a wrong or missing RPM. A frozen RPM is mitigated by store staleness
  (1 s) → FAULT.
- Failure effect: **major**. Detected by: FAULT / staleness, the tests, and the hardware
  check against the existing tachometer.
- Touches decoding / scaling: **yes**. A 1:1 port of the rb-ems-go math. The acquisition
  method changes (PCNT instead of a GPIO edge IRQ), which is an implementation detail with
  the same semantics.

## Architecture

- `ems_core/ems_rpm.c`: `ems_rpm_update`, `ems_rpm_should_send`, `ems_rpm_mark_sent`
  (00-architecture §4.4).
- `components/ems_rpm`: PCNT setup + the `rpm` task.

## Detailed requirements

- **REQ-RPM-001** `ems_rpm_update(r, pulses, &raw)` implements AC1–AC3 exactly. `window_s =
  window_ms / 1000.0`, using the **nominal** window as Go does.
- **REQ-RPM-002** PCNT (IDF v5.4 `driver/pulse_cnt.h`):
  - `pcnt_new_unit({.low_limit = -32768, .high_limit = 32767, .flags.accum_count = 1})`.
  - `pcnt_unit_add_watch_point` at both limits (required for accumulation).
  - `pcnt_unit_set_glitch_filter({.max_glitch_ns = glitch_ns})`.
  - `pcnt_new_channel({.edge_gpio_num = gpio, .level_gpio_num = -1})`.
  - Edge action: `rising` → (INCREASE, HOLD), `falling` → (HOLD, INCREASE).
  - Then `pcnt_unit_enable`, `pcnt_unit_clear_count`, `pcnt_unit_start`.
- **REQ-RPM-003** GPIO: input, internal pull-up **disabled** (the front-end has a 4.7 kΩ
  pull-up). On Rev P with a direct signal generator, no pull is needed.
- **REQ-RPM-004** Task loop: `vTaskDelayUntil(window)`. Read `pcnt_unit_get_count(&now)`.
  `pulses = (uint32_t)now − (uint32_t)prev`. Then `prev = now`, compute, publish, and feed
  the TWDT.
- **REQ-RPM-005** Sanity: if `pulses` exceeds the value for 20 000 RPM in one window, publish
  FAULT for that window and log (rate-limited). This catches noise or a wrong ppr without
  changing the math for valid input. **This is a new safety check: confirm it on the issue.**

## Tests (host, `test_rpm.c`)

| Test | AC |
|---|---|
| ppr 4, window 50 ms, 10 pulses → raw 3000, rpm 3000; next 0 pulses α 0.2 → raw 0, rpm 2400 | AC1, AC2 |
| ppr 1, window 20 ms, 1 pulse → 3000; next 0 pulses: α 1 → 0, α 0 → 3000; α 1.7 clamped = 1, α −0.3 clamped = 0 | AC3 |
| wrap: prev 0xFFFFFFF0, now 0x00000010 (as int32) → 32 pulses | AC4 |
| send rule sequence (mindelta 5, maxgap 3000, all at t = 0..6 ms) → 1000, 1005, 2000, 0 | AC6 |
| maxgap: 2400 at t0 sent, 2401 at t0+10 skipped, 2402 at t0+maxgap sent | AC6 |
| failed send: should_send(1500) true, not marked; should_send(1500) again → true | AC6 |
| sanity limit: pulses for 25 000 RPM → reported as invalid | REQ-RPM-005 |

## Hardware check [HW]

Rev P: function generator (3.3 V square) directly on GPIO 15 with edge `rising`, then
through the H11L1 front-end with edge `falling` (PCB.md §7) → AC7. On the aircraft →
AC8, with the engine owner present. Confirm ppr from the engine documentation first.

## Out of scope

Period measurement for very low RPM (future, MCPWM capture). Second RPM input.

## Process

- [ ] Requirement · [ ] Architecture · [ ] Implementation · [ ] Automation test ·
  [ ] Hardware check · [ ] Deploy
