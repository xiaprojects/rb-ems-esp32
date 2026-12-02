# WP02: USB wired link to RB-01 (node side) [L1]

**Issue title:** `USB link: JSON lines + CRC-16 over USB-Serial-JTAG to RB-01`
**Priority:** L1 (first link, first end-to-end MVP together with WP02B) · **Depends on:** WP00, WP01

## Requirement

The node must deliver every channel to the RB-01 Raspberry Pi 5 over the native USB port.
The line protocol is specified in [link-protocol.md §3](../link-protocol.md#3-usb-json-lines-with-crc).
Lines are checked by a CRC, the link survives unplug, replug and resets, and a stalled host
never blocks sensing. Who needs it: the pilot (data on RB-01) and the installer (one cable,
no extra hardware).

## Acceptance criteria

- **AC1** CRC-16/CCITT-FALSE of `"123456789"` = `0x29B1`.
- **AC2** Data and heartbeat lines are **byte-identical** to the golden vectors in §Tests-2.
- **AC3** Every 250 ms a partial line (`"k":"d"`) carries the channels updated since the last
  line (OK → `d`, FAULT → `f`). Every 1000 ms a **snapshot** (`"k":"s"`) carries all
  configured channels, each exactly once.
- **AC4** A line never exceeds 1024 bytes. A snapshot that does not fit is split into
  several lines, each with its own `seq`.
- **AC5** `seq` increments by 1 per data line and wraps 65535 → 0.
- **AC6** A host heartbeat line with a valid CRC marks the link healthy. A line with a bad
  CRC, bad JSON, `v ≠ 1` or an unknown `k` is dropped and counted in `drop`, and has no
  other effect.
- **AC7** The USB link is **unhealthy** when no valid host heartbeat arrived in the last
  `hbTimeout_ms` (default 2000) or the host is disconnected.
- **AC8** With no host reading (cable unplugged, or bridge stopped), no task blocks for
  more than 20 ms per write. The sensor tasks keep their period. Unsent lines are dropped
  and counted.
- **AC9** After a partial write, the next line is preceded by `\n`, so the receiver
  resynchronises (the partial line fails its CRC on the RB-01 side).
- **AC10** A node heartbeat line goes out every 1000 ms (link-protocol.md §3), with
  `cfgErr` from WP00 and `drop` = the count of rejected host lines.
- **AC11 [HW]** End to end with WP02B: values on the RB-01 EMS page. 20 unplug/replug cycles
  and 5 node resets during traffic all recover with no manual action, and the first full
  snapshot arrives ≤ 1 s after the bridge reopens the port.
- **AC12 [HW]** No ESP-IDF log text ever appears on the native USB port after boot.
- Always: no new `/setEMS` keys. FAULT channels are listed by name in `f` (deviation D2).

## Safety assessment

- Failure effects: lost values (link down → RB-01 shows no data, and the bridge raises the
  "EMS link" alert, WP02B), or a **frozen value**, which is mitigated: store staleness →
  FAULT (REQ-STO-004), and the bridge requires fresh lines.
- A corrupted value would be misleading. It is mitigated by USB CRC + line CRC-16 + strict
  parsing on both sides.
- Failure effect: **major** (sole wired path). Detected by: link-lost alert on RB-01.
- Touches decoding / scaling / framing: **no** (new interface, specified in link-protocol.md).

## Architecture

- `ems_core/ems_crc.c`: CRC.
- `ems_core/ems_proto.c`: line encoders and host-line parser (00-architecture §4.6).
- `ems_core/ems_usb_sched.c`: **pure** scheduling logic (when to emit partial vs snapshot,
  seq, split, drop accounting). It is host-tested with an injected clock and an injected writer.
- `components/ems_link/link_usb.c`: the `usb_serial_jtag` driver, TX/RX task, health flag.
- `components/ems_link/link_manager.c`: a health registry (`link_manager_set_health(LINK_USB,
  bool)`, `link_manager_should_send(LINK_x)`). In this WP only USB exists, so it is always
  "send". WiFi and BLE plug in later.

## Detailed requirements

### Encoding (exact; the golden vectors depend on it)

- **REQ-USB-001** The data line JSON has no whitespace, and its key order is
  `k, v, seq, t, d, f`. `k` = `"d"` (partial) or `"s"` (snapshot), `v` = 1, `t` = uptime in ms (uint32, wraps).
- **REQ-USB-002** `d` entries are in **ascending `ch`** order, `"name":value`. Floats use
  `printf("%.3f")`. Ints (`value_type` int, RPM, discretes) use `"%d"` of the stored value
  rounded with `lroundf`. NaN or Inf is never emitted: such a value is treated as FAULT.
- **REQ-USB-003** `f` is a JSON array of names in ascending `ch` order. It is always present
  (it may be `[]`). `d` is always present (it may be `{}`).
- **REQ-USB-004** Line = JSON + `*` + 4 **uppercase** hex digits of CRC-16/CCITT-FALSE
  (poly 0x1021, init 0xFFFF, refin/refout false, xorout 0) over the JSON bytes + `\n`.
- **REQ-USB-005** The heartbeat key order is `k, v, node, fw, up, wifi, ble, cfgErr, drop`.
  `k` = `"hb"`. `fw` = `EMS_FW_VERSION "+" EMS_FW_BUILD`. `up` = uptime in seconds.
  `wifi` / `ble` = current health of those links (false until WP07/WP08). `drop` = rejected
  host lines since boot (uint32).

### Parsing host lines

- **REQ-USB-010** RX accumulates bytes up to `\n` (max 256; longer → discard until the next
  `\n`, count a drop). It splits at the **last** `*`, verifies the 4 hex digits = CRC of
  the prefix, parses the JSON with cJSON, requires `v == 1`, and dispatches on `k`. Only
  `"hb"` is known in v1. `\r` before `\n` is tolerated.

### Scheduling

- **REQ-USB-020** Every 250 ms (`vTaskDelayUntil`): take the dirty items for consumer USB.
  If ≥ 1 item exists, emit a partial data line (`"k":"d"`). Every 4th tick (1000 ms), emit a
  **snapshot** instead, with `"k":"s"` and the same fields (all configured channels, which
  also clears the USB dirty bits). Each configured name appears exactly once across the
  snapshot line(s).
- **REQ-USB-021** Split: if adding the next item would exceed 1024 bytes including the CRC
  suffix, close the current line and start a new one (new `seq`).
- **REQ-USB-022** The heartbeat goes out every 1000 ms, right after the snapshot.
- **REQ-USB-023** The link only transmits when the host is connected
  (`usb_serial_jtag_is_connected()` if the IDF version provides it; otherwise always). It
  transmits regardless of health: health only drives failover.

### Driver

- **REQ-USB-030** `usb_serial_jtag_driver_install({tx_buffer_size = 4096, rx_buffer_size = 512})`.
- **REQ-USB-031** Writes use `usb_serial_jtag_write_bytes(buf, len, pdMS_TO_TICKS(20))`. If
  `written < len`: count `tx_drop` and set `need_resync`. The next write starts with `"\n"`.
- **REQ-USB-032** Reads use `usb_serial_jtag_read_bytes(buf, n, pdMS_TO_TICKS(50))` in the
  same task loop (or a separate RX task at the same priority). They never block longer.
- **REQ-USB-033** `CONFIG_ESP_CONSOLE_SECONDARY_NONE=y` (WP00). **No** `printf`, `ESP_LOG`
  or stdout redirection may target USB-Serial-JTAG.
- **REQ-LNK-001** `link_manager` keeps `healthy[LINK_USB]`. `link_usb` sets it from
  REQ-USB AC7. `link_manager_any_healthy()` feeds the status LED (fast blink when false).

## Tests (host)

**1. CRC** (`test_crc.c`): `"123456789"` → 0x29B1. Empty → 0xFFFF.

**2. Golden lines** (`test_proto.c`). These are exact byte strings, each followed by `\n`:

```
{"k":"d","v":1,"seq":0,"t":1000,"d":{"egt1":712.500,"enginerpm":2450},"f":["egt3"]}*5378
{"k":"d","v":1,"seq":65535,"t":0,"d":{},"f":[]}*798D
{"k":"hb","v":1,"node":4,"fw":"0.1.0+abc1234","up":12,"wifi":false,"ble":false,"cfgErr":false,"drop":0}*DCFA
{"k":"s","v":1,"seq":1,"t":2000,"d":{"egt1":712.500,"gearnose":1},"f":["egt3"]}*B785
```

Inputs for the first line: items `{ch 0 egt1 712.5 FLOAT OK}`, `{ch 2 egt3 FAULT}`,
`{ch 32 enginerpm 2450 INT OK}` (passed in a shuffled order, to verify the sort).
Inputs for the snapshot line (seq 1, t 2000): `{ch 0 egt1 712.5 FLOAT OK}`, `{ch 2 egt3 FAULT}`,
`{ch 40 gearnose 1 INT OK}`.

**3. Host parser:** `{"k":"hb","v":1}*4B8E` → OK hb. The same with `*4B8F` → CRC error.
`{"k":"hb","v":2}` with a correct CRC → version error. `{"k":"xx","v":1}` with a correct CRC
→ unknown kind. `garbage` → error. A line with `\r` → OK. A NaN value in the items → it goes to `f`.

**4. Scheduler** (`test_usb_sched.c`, fake clock and writer):
- 8 ticks with one channel updated each tick → 6 partial lines + 2 snapshots, seq 0..7 contiguous.
- No updates → no partial lines, but a snapshot every 4th tick (AC3).
- 64 configured channels with long names → the snapshot is split into ≥ 2 lines, each
  ≤ 1024 bytes and individually CRC-valid (AC4).
- seq at 65535 → the next is 0 (AC5).
- The writer returns a short write → the next output starts with `\n`, and `tx_drop` is
  incremented (AC8, AC9).
- Health: hb at t = 0 → healthy until t = 2000, unhealthy at t = 2001. A bad-CRC line does
  not refresh health and increments `drop` (AC6, AC7).

## Hardware check [HW]

DevKitC-1 native "USB" port ↔ Pi 5 running `ems-link` (WP02B), or plain
`cat /dev/ttyACM0` on a PC before WP02B exists. Check:
- Line rate ~4/s, snapshot 1/s, heartbeat 1/s.
- Stop the reader for 60 s: the TC task period stays 1000 ms (UART0 log timestamps).
- Unplug/replug ×20 and press reset ×5 during traffic → AC11.
- Inspect the USB stream after boot for any log text → AC12.

## Out of scope

The RB-01 bridge (WP02B). WiFi/BLE failover logic (WP07/WP08). Host → node commands (reserved).

## Process

- [ ] Requirement · [ ] Architecture (link-protocol.md updated if anything changes) ·
  [ ] Implementation · [ ] Automation test · [ ] Hardware check · [ ] Deploy
