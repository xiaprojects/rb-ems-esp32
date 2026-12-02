# WP01: Thermocouples, bank A (SPI2, 6 channels) [S1]

**Issue title:** `Thermocouples: MAX31855/MAX31856 on SPI banks, bank A`
**Priority:** S1 (highest) · **Depends on:** WP00 · **Label:** enhancement

## Requirement

The EMS must read 6 K-type thermocouples (EGT 1–4, CHT 2–3) once per second through
MAX31856 (PCB) or MAX31855 (breakout) converters on SPI2. The decoding must be identical to
rb-ems-go. The pilot needs this as the minimum engine temperature picture. A failing probe
or chip must be reported as FAULT and must never affect the other probes.

The bank driver is **generic**: the same code serves bank B (SPI3) in WP05. This WP only
has to verify bank A on hardware.

## Acceptance criteria

- **AC1** MAX31855 decode matches every datasheet vector in §Tests-1 (thermocouple and
  internal temperature).
- **AC2** MAX31855 fault bits give `EMS_ERR_FAULT`, and the status text matches §Tests-2.
- **AC3** MAX31856 LTC decode matches every vector in §Tests-3.
- **AC4** MAX31856 init framing is exactly: write CR0=0x80, read CR1, write CR1 with the low
  nibble = type and the high nibble preserved (§Tests-4).
- **AC5** MAX31856 per-cycle framing is exactly: read CR0+CR1 (2 bytes from 0x00), then read
  LTC (3 bytes from 0x0C). If the readback differs, the chip is re-initialised, `reinit` is
  reported, and the cycle result is FAULT (D1).
- **AC6** Chip-absent detection gives `EMS_ERR_NO_RESPONSE` for: MAX31855 raw 0x00000000
  and 0xFFFFFFFF. MAX31856 LTC 0x000000 and 0x7FFFFF, and a CR readback mismatch (which
  gives FAULT through AC5).
- **AC7** Manual CS sequence: High, Low, transfer, High. CS is released even when the
  transfer fails.
- **AC8** Each published value is `temp * r0 + r0Offset`.
- **AC9** In one bank cycle, a sensor that fails (bus error, no response, fault) is published
  as FAULT. Every other sensor of the bank is still read and published in the same cycle.
- **AC10 [HW]** Accuracy: within ±2 °C of a reference at 0 °C (ice bath) and ~100 °C
  (boiling water, corrected for altitude), on all 6 channels.
- **AC11 [HW]** With a chip disconnected (CS wire or module removed), that channel is FAULT
  within 2 s and the other 5 keep updating at 1 Hz.
- **AC12 [HW]** Bank cycle time ≤ 1000 ms with 6 MAX31856.
- Always: payload keys = config `name` (`egt1`…). There are no new alert titles (alerts are WP02B/WP07).

## Safety assessment

- On failure, the pilot sees a missing value (FAULT → omitted) or, in the worst case, a
  **misleading temperature** if the decoding is wrong.
- Failure effect: **major** (EGT/CHT drive engine-management decisions). Detected by: FAULT
  status → probe failure alert (WP02B/WP07), host tests against the datasheet vectors, and
  the hardware calibration check.
- Touches sensor decoding / framing: **yes**. The decode is a 1:1 port of rb-ems-go.
  **Framing deviation D1** (MAX31856 init-once + readback): the owner's explicit approval
  must be recorded on this issue before merge.

## Architecture

- `ems_core/ems_decode.c`: `ems_decode_max31855`, `ems_decode_max31856_ltc`.
- `ems_core/ems_max3185x.c`: chip framing over `ems_spi_dev_t` (00-architecture §4.3) +
  CS helper + bank cycle.
- `components/ems_tc`: IDF SPI master glue, CS GPIOs, one task per configured SPI bus.

## Detailed requirements

### Decoding (port of `../rb-ems-go/main/egt.go`)

- **REQ-TC-001** `ems_decode_max31855(raw)`:
  - `fault = raw & 0x00010000`, `scv = raw & 0x4`, `scg = raw & 0x2`, `oc = raw & 0x1`.
  - `tc14 = (raw >> 18) & 0x3FFF`. If bit 13 is set, sign-extend (set bits 14–15 of the int16).
    `tc_c = tc14 * 0.25`.
  - `int12 = (raw >> 4) & 0xFFF`. If bit 11 is set, sign-extend. `internal_c = int12 * 0.0625`.
  - If `fault`: `tc_c = -500.0` (parity with Go). The status text is `"FAULT"`, plus
    `" (Short to VCC)"` if scv, `" (Short to GND)"` if scg, `" (Open Circuit)"` if oc, in that order.
- **REQ-TC-002** `ems_decode_max31856_ltc(b[3])`:
  - `raw = b0<<16 | b1<<8 | b2` (unsigned 24-bit in an int32).
  - `code19 = raw >> 5`. If `code19 & (1<<18)`: `code19 -= (1<<19)`.
  - Result `code19 * 0.0078125` °C.

### Framing

- **REQ-TC-010** MAX31855 read: one 4-byte transaction, tx = NULL, raw = big-endian
  rx[0..3]. raw == 0 → NO_RESPONSE. raw == 0xFFFFFFFF → NO_RESPONSE. Decoded fault → FAULT.
  Otherwise OK with `tc_c`.
- **REQ-TC-011** MAX31856 register access: write = `[reg | 0x80, data…]`. Read = `[reg & 0x7F,
  0x00 × n]`, with the data in rx[1..n].
- **REQ-TC-012** `ems_max31856_init(type)`: (1) write CR0 (0x00) = 0x80. (2) read CR1 (0x01),
  1 byte. (3) write CR1 = `(cr1 & 0xF0) | (type & 0x0F)`. Types: K = 0x03 (also for kind
  `MAX31856`), J = 0x02, T = 0x07.
- **REQ-TC-013** `ems_max31856_read(type)`:
  1. Read 2 bytes from 0x00 → CR0, CR1. If `CR0 != 0x80` or `(CR1 & 0x0F) != type`: call
     init, set `*reinit = true`, return `EMS_ERR_FAULT` (this cycle has no valid
     conversion yet).
  2. Read 3 bytes from 0x0C → raw24. 0x000000 or 0x7FFFFF → NO_RESPONSE.
  3. Otherwise decode (REQ-TC-002) → OK.
- **REQ-TC-014** CS helper `ems_spi_cs_xfer(cs_set_fn, cs_ctx, xfer, …)`: cs(1), cs(0),
  xfer, cs(1). It returns the xfer result and **always** releases CS.

### Bank cycle

- **REQ-TC-020** `ems_tc_bank_cycle(const ems_tc_bank_t *bank, ems_publish_fn publish, void *ctx)`.
  For each **enabled** sensor in config order: read with the kind-specific function, apply
  `ems_scale`, and publish OK with the value, or FAULT. Between sensors call
  `clk->delay_ms(20)`. The function never returns early.
- **REQ-TC-021** At task start, call `ems_max31856_init` for each MAX31856, then wait 250 ms
  before the first cycle (first conversion ≈ 150 ms).
- **REQ-TC-022** Rate-limited logging per REQ-GEN-020: log the transition into FAULT with the
  reason (bus / no response / fault text / reinit), and the recovery.

### Platform (`ems_tc`)

- **REQ-TC-030** One task per SPI bus that has ≥ 1 enabled sensor (`tc_a` for spi2, `tc_b`
  for spi3). Each bus is **owned by exactly one task**, so no bus lock is needed.
- **REQ-TC-031** `spi_bus_initialize(host, {sclk, mosi, miso, max_transfer_sz 16},
  SPI_DMA_DISABLED)`. One `spi_device` per distinct `spiMode` on that bus, with
  `spics_io_num = -1` and `clock_speed_hz = busSpeed`. Use `spi_device_polling_transmit`.
- **REQ-TC-032** Configure every CS GPIO as an output, driven **high before**
  `spi_bus_initialize`.
- **REQ-TC-033** The task loop uses `vTaskDelayUntil` with a period of 1000 ms and feeds the
  TWDT every cycle.

## Tests (host, `test/host/test_max3185x.c`)

Use a fake SPI device that records every transaction (tx bytes, length) and answers from a
register map (MAX31856) or a fixed frame (MAX31855), like `fakeSpiConn` / `fakeMAX31856` in
`../rb-ems-go/main/egt_test.go`.

**1. MAX31855 vectors** (frame = `(tc14 & 0x3FFF)<<18 | (int12 & 0xFFF)<<4`), MAX31855 datasheet table:

| tc14 | int12 | tc_c | internal_c |
|---|---|---|---|
| 0x1900 | 0x000 | 1600.00 | 0 |
| 0x0FA0 | 0x000 | 1000.00 | 0 |
| 0x0193 | 0x000 | 100.75 | 0 |
| 0x0064 | 0x000 | 25.00 | 0 |
| 0x0000 | 0x000 | 0.00 | 0 |
| 0x3FFF | 0x000 | −0.25 | 0 |
| 0x3FFC | 0x000 | −1.00 | 0 |
| 0x3C18 | 0x000 | −250.00 | 0 |
| 0x0000 | 0x7F0 | 0 | 127.0 |
| 0x0000 | 0x649 | 0 | 100.5625 |
| 0x0000 | 0x190 | 0 | 25.0 |
| 0x0000 | 0xFFF | 0 | −0.0625 |
| 0x0000 | 0xFF0 | 0 | −1.0 |
| 0x0000 | 0xEC0 | 0 | −20.0 |
| 0x0000 | 0xC90 | 0 | −55.0 |

**2. MAX31855 faults** (frame tc14 0x0064, int12 0x190, | 0x00010000 | bits): bits 0x1 →
`"FAULT (Open Circuit)"`, 0x2 → `"FAULT (Short to GND)"`, 0x4 → `"FAULT (Short to VCC)"`,
0x0 → `"FAULT"`. In every case `tc_c == -500` and the read returns `EMS_ERR_FAULT`.

**3. MAX31856 LTC vectors** (MAX31856 datasheet):

| raw24 | °C |
|---|---|
| 0x640000 | 1600 |
| 0x3E8000 | 1000 |
| 0x064F00 | 100.9375 |
| 0x019000 | 25 |
| 0x000100 | 0.0625 |
| 0x000020 | 0.0078125 |
| 0xFFFFE0 | −0.0078125 |
| 0xFFFC00 | −0.25 |
| 0xFFF000 | −1 |
| 0xF06000 | −250 |

**4. MAX31856 init framing:** register map with CR1 = 0x03 (power-on default). Init with
type T (0x07) → transactions start with address bytes `0x80, 0x01, 0x81`. Afterwards
CR0 == 0x80 and CR1 == 0x07. With CR1 preset to 0x43, init K → CR1 == 0x43 (high nibble kept).

**5. MAX31856 cycle framing:** after init, a read performs exactly 2 transactions: address
`0x00` length 3, then address `0x0C` length 4. Corrupt CR0 in the fake (e.g. 0x00) → the
read returns FAULT with `reinit == true`, the init transactions follow, and the next read is OK.

**6. No response:** MAX31855 0x00000000 / 0xFFFFFFFF → NO_RESPONSE. MAX31856 LTC 0x000000 /
0x7FFFFF → NO_RESPONSE. Fake transport error → BUS.

**7. CS:** recording CS fake → sequence `H,L,X,H` for both a successful and a failing xfer.

**8. Bank cycle:** a 6-sensor bank where sensor 3 fails with BUS → the publish callback is
called 6 times, in order. Sensor 3 is FAULT and the others are OK with scaled values
(r0 0.93, r0Offset 1.0 on sensor 1: 100.75 → 94.6975). Disabled sensors are never read.

## Hardware check [HW]

Rev P: DevKitC-1 + 6 MAX31856 breakouts per PCB.md §2.1 (bank A pins). Probes in an ice bath,
then boiling water, next to a reference thermometer. Log the 6 readings over 60 s.
Disconnect one module's CS wire: FAULT within 2 s, the others unaffected. Measure the cycle
time from the log timestamps. **Also record (for the open item) what an unplugged *probe*
reads**: without open-circuit detection, the MAX31856 may not flag it.

## Out of scope

Bank B verification (WP05). MAX31856 open-circuit detection (open item). MAX31865 RTD
(not required on this node).

## Process

- [ ] Requirement · [ ] Architecture · [ ] **Owner approval of D1 recorded** ·
  [ ] Implementation · [ ] Automation test · [ ] Hardware check · [ ] Deploy
