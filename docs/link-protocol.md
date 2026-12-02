# RB-EMS link protocol (ESP32-S3 node ↔ RB-01)

Interface specification between the rb-ems-esp32 sensor node and the RB-01 display unit
(Raspberry Pi 5). It is written for the firmware side (this repo) and for the RB-01 side:
the bridge daemon `ems-link`, a new module to be added to `../rb-ems-go`.

Status: **draft v1**. Changing any field, line format or ID here is an interface change. It
needs an issue and a bump of the protocol version (`"v"`).

## 1. Link priority

The links are implemented in this order and preferred at runtime in this order:

| Prio | Link | Physical | Encoding | RB-01 side |
|---|---|---|---|---|
| 1 | **USB** (wired) | ESP32-S3 native USB (USB-Serial-JTAG, GPIO 19/20) → Pi 5 USB-A, `/dev/ttyACM*` | JSON lines + CRC-16 (§3) | `ems-link` bridge → `/setEMS`, `/alert` |
| 2 | **WiFi** | 802.11 b/g/n STA on the RB-01 network | HTTP `POST /setEMS` + `/alert`, same as rb-ems-go (§4) | none (existing REST API) |
| 3 | **BLE** | Bluetooth LE 5, GATT notify | 8-byte binary frames, batched (§5) | BlueZ client in `ems-link` |
| — | CAN | *future option, not in scope now* (§7) | | |

### Why USB for the wired link

- **Needs nothing extra:** the ESP32-S3's native USB costs no GPIO and no transceiver. The
  Pi 5 sees a CDC-ACM serial port with no driver.
- Full-speed USB bulk transfers carry a CRC-16 and are retried by the hardware. The line
  CRC (§3) also catches partial lines around a reconnect.
- **Assumption:** the node is mounted **in the panel, close to RB-01** (cable ≤ 1.5 m,
  never routed through the engine bay). The thermocouple wires run to the node anyway. If
  that assumption changes, reconsider CAN (§7).

### USB robustness measures (required)

| Risk | Measure |
|---|---|
| Re-enumeration after ESD, brown-out or node reset: 1–3 s gap, the port name may change | udev rule → fixed `/dev/rb-ems` (by VID 0x303A + the node's USB serial number). The bridge reopens the port every 500 ms until it is back. The node detects the host with `usb_serial_jtag_is_connected()` + the RB-01 heartbeat |
| Connector working loose under vibration | **Locking connector** on the node (JST-GH 4-pin, see PCB.md §10), harness cable to USB-A, USB-A secured at the Pi |
| Ground loop / noise | Short cable kept in the panel, common-mode choke + ESD on D+/D−. Optional **ADuM3160** USB isolator footprint |
| Pi 5 cuts USB power on its own undervoltage | The node is powered from the **aircraft bus**. VBUS is only OR-ed in as bench power |
| Logs mixed with data | **Data only on USB.** ESP-IDF console/logs go to **UART0** (GPIO 43/44: test pads, DevKitC "UART" port) |

### Runtime policy (`linkMode`)

- `"failover"` (default):
  - **USB always transmits** while a host is connected.
  - **WiFi** posts only while USB is *unhealthy*. It stays associated for a fast failover.
  - **BLE** advertises and notifies only while USB and WiFi are both unhealthy.
- `"all"`: every enabled link transmits all the time (bench and diagnostics).

A link is **healthy** when:
- **USB:** the host is connected **and** an RB-01 heartbeat line arrived in the last 2 s.
- **WiFi:** the last `POST /setEMS` returned 200 within the last 3 s.
- **BLE:** a central is connected and subscribed.

RB-01 may receive the same value over two links during a failover. This is harmless,
because values are idempotent.

## 2. Channel table

Each value has a sensor `name`, which is the `/setEMS` payload key as in rb-ems-go. USB and
WiFi use the name directly. BLE frames are binary, so each value also has a fixed
**channel number** (`ch`, 0–63), set by the `"ch"` field in the config. The bridge keeps
the same table.

| ch | Default name | Source | Unit |
|---|---|---|---|
| 0–5 | egt1, egt2, egt3, egt4, cht2, cht3 | TC bank A (SPI2) | °C |
| 6–11 | cht1, cht4, outsidetemperature, tcspare1, tcspare2, tcspare3 | TC bank B (SPI3) | °C |
| 16 | oilpressure | ADS1115 #1 AIN0 | bar (after r0/r0Offset) |
| 17 | oiltemperature | ADS1115 #1 AIN1 | °C |
| 18 | batteryvoltage | ADS1115 #1 AIN2 | V |
| 19 | sensor5v | ADS1115 #1 AIN3 | V |
| 20–23 | adc2a0 … adc2a3 | ADS1115 #2 AIN0–3 | per config |
| 32 | enginerpm | PCNT | rpm |
| 40–42 | gearnose, gearleft, gearright | discretes | 0/1 |
| 48–63 | reserved | | |

## 3. USB: JSON lines with CRC

- 115200 baud is nominal. CDC-ACM ignores it, and the real throughput is USB full speed.
- UTF-8, one message per line, terminated by `\n`.
- **Line format:** `<json>*<CRC>\n`. `<CRC>` is 4 uppercase hex digits, **CRC-16/CCITT-FALSE**
  (poly 0x1021, init 0xFFFF, no reflection, no xor-out) computed over the bytes of `<json>`
  only. Lines with a bad CRC, a bad JSON or an unknown `"v"` are **dropped and counted**,
  never partially applied.
- Maximum line length 1024 bytes. A larger snapshot is split into several lines.
- **Canonical encoding** (needed for reproducible CRCs and tests): no whitespace, fixed key
  order as in the examples, `d`/`f` entries in ascending `ch` order, floats `%.3f`, integers
  `%d`, never NaN/Inf. The examples below are exact golden vectors with correct CRCs.

### Node → RB-01: data (`"k":"d"`)

```
{"k":"d","v":1,"seq":0,"t":1000,"d":{"egt1":712.500,"enginerpm":2450},"f":["egt3"]}*5378
```

| Field | Meaning |
|---|---|
| `k` | message kind, `"d"` = data |
| `v` | protocol version, 1 |
| `seq` | rolling counter 0–65535 per line. A gap means lost lines |
| `t` | node uptime in ms |
| `d` | map name → value of the channels **updated since the last line**, status OK only. Temperatures and ADC are floats, RPM and discretes integers |
| `f` | names whose last read **failed** (FAULT). They are omitted from `d` |

**Rate:** one partial line (`"k":"d"`) every **250 ms** (the RPM window), carrying whatever
changed. Once per second a **snapshot** goes out instead, using **`"k":"s"`**, with the same
fields: every configured channel, OK ones in `d` and failing ones in `f`. A reconnecting
bridge is complete within 1 s. Each name appears exactly once per second across the
snapshot line(s), so the bridge counts probe failures **only from `"s"` lines**, at the
same 1 Hz cadence as the rb-ems-go daemons.

```
{"k":"s","v":1,"seq":1,"t":2000,"d":{"egt1":712.500,"gearnose":1},"f":["egt3"]}*B785
```

### Node → RB-01: heartbeat (`"k":"hb"`), 1 Hz

```
{"k":"hb","v":1,"node":4,"fw":"0.1.0+abc1234","up":12,"wifi":false,"ble":false,"cfgErr":false,"drop":0,"rst":"poweron","wdt":0}*419E
```

`drop` is the number of host lines rejected by the node (bad CRC or JSON). `rst` is the last
reset reason (`poweron`, `ext`, `sw`, `panic`, `int_wdt`, `task_wdt`, `wdt`, `brownout`, ...) and
`wdt` the number of watchdog / brown-out resets since the running image was marked valid (WP09).
`rst` and `wdt` are compatible additions: a bridge ignores unknown fields.

### RB-01 → node: heartbeat, 1 Hz

```
{"k":"hb","v":1}*4B8E
```

It marks the USB link healthy (§1). Other kinds from the host are reserved for future
commands (config read, OTA trigger) and are ignored in v1.

### Alerts over USB

The node only reports FAULT (`f`). The **bridge** runs the rb-ems-go `alert.go` tracker on
**snapshot (`"s"`) lines only**: `alertAfterFailures` consecutive snapshots with the name in
`f` → `POST /alert`, ended on the first snapshot with the name back in `d`. RB-01 sees the same alerts as from the Pi daemons.

## 4. WiFi (HTTP, same contract as rb-ems-go)

- `POST <url>` (default `http://<RB-01>/setEMS`), `Content-Type: application/json`,
  body `{ "<name>": value, ... }`. Only OK values are sent.
- Alerts: the `RBAlertTracker` state machine is ported from `alert.go` and runs **on the
  node**. `POST /alert` `{"Type":13,"Title":"<title> probe failure","Active":true}` →
  `{"Id":n}`, ended by `{"Id":n,"Active":false}`.
- HTTP timeout 1 s. A stuck RB-01 never blocks the sensor tasks.

## 5. BLE

- Peripheral name `RB-EMS-<last 2 bytes of MAC>`.
- Primary service UUID `5242454d-0001-4000-8000-00805f9b34fb` (draft, "RBEM").
  - **Frames** `…-0002-…` (notify): concatenation of `N × 9` bytes, each `[ch]` + an 8-byte
    value frame (below). Up to 27 frames per notification at MTU 247.
  - **Heartbeat** `…-0003-…` (notify, read): the heartbeat JSON of §3, without the CRC.
  - **RB-01 heartbeat** `…-0004-…` (write without response): 1 byte, 0 = alive.
- No pairing in v1. Bonding and LE Secure Connections are a Phase-10 decision.

### Value frame (8 bytes, big-endian)

| Byte | Field | Values |
|---|---|---|
| 0 | node id | 0x04 |
| 1 | status | 0 = OK, 1 = FAULT, 2 = NOT_CONFIGURED |
| 2 | seq | rolling 0–255 per channel |
| 3 | type | 1 = float32 |
| 4–7 | value | IEEE-754 float32, already scaled. NaN when status ≠ OK |

The frame is kept CAN-sized on purpose, so a future CAN link (§7) can reuse it unchanged.

## 6. RB-01 bridge (`ems-link`, in rb-ems-go)

- A Go module `link/` in `../rb-ems-go`, following the same multi-module pattern. It reuses
  `RBEMSPostData` and `alert.go` (add it to `make check-dup`). It ships a systemd unit
  and a udev rule.
- **USB:** opens `/dev/rb-ems`, checks the CRC of each line, POSTs `d` to `/setEMS`, feeds
  `f`/`d` to the alert tracker, and writes the RB-01 heartbeat at 1 Hz. On an I/O error it
  closes, retries every 500 ms and logs each reconnect.
- **BLE:** a BlueZ client maps `ch` → `name` with the table of §2 (in its JSON config).
- udev rule (example, to be completed with the real serial number):

```
SUBSYSTEM=="tty", ATTRS{idVendor}=="303a", ATTRS{serial}=="<node-mac>", SYMLINK+="rb-ems", MODE="0660", GROUP="dialout"
```

## 7. Future option: CAN (not in scope now)

Kept for installs where the node sits near the engine or shares a bus with other devices.
- Spare GPIO 35/36/37 (non-octal-PSRAM modules) for TX, RX and transceiver silent pin.
- CAN 2.0A 500 kbit/s, ID `0x500 + ch` carrying the §5 value frame, node heartbeat on 0x540,
  RB-01 heartbeat on 0x541.
- Reopening it needs its own issue: protocol bump, PCB changes and bridge support.
