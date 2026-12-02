# WP03: ADS1115 analog inputs, chip #1 (0x48) and chip #2 (0x49) [S2 + S5]

**Issue title:** `ADC: ADS1115 on I2C0 (0x48, 0x49), port of rb-ems-go adc`
**Priority:** S2 (chip #1), S5 (chip #2, config only) · **Depends on:** WP00

## Requirement

The EMS must read up to 8 analog channels (2 × ADS1115 on I2C0), single-ended or
differential, once per second. Linear scaling and the optional averaging filter must
behave exactly as rb-ems-go `adc/adc.go`. The installer needs this for battery voltage, the
sensor supply, oil pressure and temperature, and spare channels. A failing chip must not
affect the other chip or any other sensor.

## Acceptance criteria

- **AC1** The gain table (FSR mV → config bits, LSB volts) and the data-rate table (SPS →
  bits, conversion time) match §Tests-1/2. Invalid values → `EMS_ERR_ARG`.
- **AC2** The mux codes for single-ended 0–3 and differential 0-1, 0-3, 1-3, 2-3 match
  §Tests-3. Other pairs → `EMS_ERR_ARG`.
- **AC3** The config register written and the volts returned match every vector in §Tests-4.
- **AC4** Invalid options (channel 4, pair 1-2, gain 3000, rate 100) return `EMS_ERR_ARG`
  with **no I2C transaction**.
- **AC5** OS never ready → `EMS_ERR_TIMEOUT` within `2 × conv + 50 ms` after the first poll.
  Bus error / NACK → `EMS_ERR_BUS`.
- **AC6** Single-ended negative readings are clamped to 0. Differential readings are signed
  and not clamped.
- **AC7** The published value = `ems_scale(volts, r0, r0Offset)`, then the averaging filter
  if `average_level > 0`, then truncation toward zero if `value_type == int`, all exactly as
  rb-ems-go.
- **AC8** With chip 0x49 absent, every 0x49 channel is FAULT and every 0x48 channel is still
  OK in the same cycle.
- **AC9 [HW]** Each channel is within ±0.5 % of a calibrated multimeter at 3 points
  (10 %, 50 %, 90 % FSR), for every gain used in the config.
- **AC10 [HW]** The on-board scaling is verified: battery input 9 / 14 / 28 V →
  `batteryvoltage` within ±0.1 V, and `sensor5v` within ±0.05 V.
- Always: payload keys = config names. The defaults ship only `batteryvoltage` and
  `sensor5v` (00-architecture §9.3).

## Safety assessment

- Failure effects: a missing or wrong oil pressure / temperature / battery reading.
- Failure effect: **major** (oil pressure). Detected by: FAULT → alert, host tests against
  the datasheet tables, and the hardware calibration.
- Touches decoding / scaling / framing: **yes**. A 1:1 port of rb-ems-go. **No deviation.**

## Architecture

- `ems_core/ems_ads1115.c`: tables, mux, `ems_ads1115_read` over `ems_i2c_bus_t`.
- `ems_core/ems_scale.c`: `ems_scale`, `ems_avg_apply`.
- `ems_core/ems_adc_cycle.c`: cycle over the configured ADC channels with a publish
  callback (host-testable, like the TC bank cycle).
- `components/ems_adc`: the IDF `i2c_master` bus + one device handle per address, and the
  `adc` task.

## Detailed requirements (port of `../rb-ems-go/adc/adc.go`)

- **REQ-ADC-001** Config word = `0x8000 (OS start) | mux | gain_bits | 0x0100 (single-shot) |
  dr_bits | 0x0003 (comparator disabled)`.
- **REQ-ADC-002** Read sequence:
  1. Write `[0x01, cfg >> 8, cfg & 0xFF]`.
  2. `delay(conv + 10 ms)`.
  3. Poll: write `[0x01]`, read 2 bytes → `u`. If `u & 0x8000` → ready. Otherwise, if
     `now > deadline` (set before the first poll to `now + 2·conv + 50 ms`) → TIMEOUT, else
     `delay(10 ms)` and repeat.
  4. Write `[0x00]`, read 2 bytes → `raw = (int16)(b0 << 8 | b1)`.
  5. `v = raw * lsb`. If `clamp0 && v < 0` → 0.
- **REQ-ADC-003** `clamp0 = (channel_neg < 0)` (single-ended), as in Go.
- **REQ-ADC-004** Defaults when the field is missing: `gain_mv` 6144, `dr_sps` 128 (applied
  by the config, WP00).
- **REQ-ADC-005** Averaging (per channel, state kept across cycles, updated only on a
  successful read): if `level > 0`: if the state exists, `val = (state * level + val) /
  (level + 1)`. Then `state = val`. The int truncation applies to the published value only
  (`(float)(int)val`). The filter state stays float.
- **REQ-ADC-006** Cycle: channels in config order, with `delay_ms(50)` between channels
  (Go parity). Each channel publishes OK or FAULT. Period 1000 ms. If one cycle needs longer
  (e.g. 8 channels at 8 SPS ≈ 1.5 s), the period stretches to the cycle length and a warning
  is logged once at boot with the computed minimum period.
- **REQ-ADC-007** Platform: `i2c_new_master_bus({port 0, sda, scl, glitch_ignore_cnt 7,
  enable_internal_pullup false})`, and one `i2c_master_bus_add_device` per distinct
  address at the configured speed. The transfer callback uses `i2c_master_transmit` /
  `i2c_master_transmit_receive` with a **50 ms timeout**. Delays use `vTaskDelay`.
- **REQ-ADC-008** After 3 consecutive BUS errors on the same device, call
  `i2c_master_bus_reset()` once (bus recovery from a stuck SDA). Log it.

## Tests (host, `test_ads1115.c`, fake I2C like `fakeADS1115` in rb-ems-go)

**1. Gain:** 6144→0x0000/187.5e-6 · 4096→0x0200/125e-6 · 2048→0x0400/62.5e-6 ·
1024→0x0600/31.25e-6 · 512→0x0800/15.625e-6 · 256→0x0A00/7.8125e-6. Invalid: 0, 5000, 128, −1.

**2. Data rate:** 8→0x0000/125 ms · 16→0x0020/63 · 32→0x0040/32 · 64→0x0060/16 ·
128→0x0080/8 · 250→0x00A0/4 · 475→0x00C0/3 · 860→0x00E0/2. Invalid: 0, 100, 1000. The
conversion time is ≥ 1/SPS − 1 ms.

**3. Mux:** SE 0→0x4000, 1→0x5000, 2→0x6000, 3→0x7000 (invalid −1, 4). Diff 0-1→0x0000,
0-3→0x1000, 1-3→0x2000, 2-3→0x3000 (invalid 1-0, 0-2, 1-2, 3-2, 0-0).

**4. Read vectors** (fake answers OS ready immediately):

| Case | addr | ch / neg | gain | SPS | conv raw | config written | volts |
|---|---|---|---|---|---|---|---|
| AIN0 full scale | 0x48 | 0 / − | 4096 | 860 | 0x7FFF | 0xC3E3 | 32767 × 125e-6 |
| AIN3 mid | 0x48 | 3 / − | 512 | 475 | 16384 | 0xF9C3 | 0.256 |
| SE negative clamped | 0x48 | 1 / − | 6144 | 860 | −10 | 0xD1E3 | 0 |
| SE negative, clamp off* | 0x48 | 1 / − | 6144 | 860 | −16 | 0xD1E3 | −16 × 187.5e-6 |
| Diff 0-1 signed | 0x49 | 0 / 1 | 2048 | 860 | −32768 | 0x85E3 | −2.048 |
| Diff 2-3 | 0x49 | 2 / 3 | 256 | 860 | 100 | 0xBBE3 | 100 × 7.8125e-6 |

*Call `ems_ads1115_read` directly with `clamp0 = false`.

**5. Errors:** fake never sets OS → TIMEOUT. Fake transport error → BUS. Fake at 0x4A while
reading 0x48 → BUS (NACK). The 4 invalid option sets → ARG, and the fake recorded **zero**
writes.

**6. Filter / int:** level 0 → passthrough. Level 50, inputs 10.0 then 61.0 → 10.0, then
(10·50 + 61)/51 = 11.0. A failed read in between does not change the state. value_type int:
11.9 → 11, −11.9 → −11.

**7. Cycle independence:** channels on 0x48 and 0x49, fake 0x49 absent → 0x48 channels OK,
0x49 FAULT, all published once.

## Hardware check [HW]

Rev P: 2 ADS1115 breakouts (ADDR GND / VDD) per PCB.md §2.2. Bench supply + multimeter
→ AC9. Rev A: battery divider and 5 V monitor → AC10. Pull the 0x49 module → AC8.

## Out of scope

NTC linearisation, ratiometric correction (open items). ALERT/RDY pin use.

## Process

- [ ] Requirement · [ ] Architecture · [ ] Implementation · [ ] Automation test ·
  [ ] Hardware check · [ ] Deploy
