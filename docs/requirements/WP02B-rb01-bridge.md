# WP02B: RB-01 bridge `ems-link` (in `../rb-ems-go`) [L1]

**Repository:** `github.com/xiaprojects/rb-ems-go`. Implement it **there**, under *that*
repo's `AGENTS.md` and `docs/development-process.md`, with its own issue.
**Issue title (rb-ems-go):** `ems-link: bridge ESP32 EMS node (USB serial) to /setEMS and /alert`
**Priority:** L1 · **Depends on:** the protocol of WP02 (link-protocol.md §3). It can be
developed in parallel with WP02 against the golden vectors.

## Requirement

RB-01 must show the readings of the ESP32-S3 EMS node exactly as it shows the readings of
the Pi-based daemons, with the same `/setEMS` keys and the same probe-failure alerts. It
must also tell the pilot when the node link is lost. The bridge reads the node's USB serial
line protocol and replays it to the local RB-01 REST API.

## Acceptance criteria

- **AC1** Line CRC check: `"123456789"` → 0x29B1, and the golden lines of WP02 §Tests-2 are
  accepted. Altering any byte → rejected.
- **AC2** For every accepted `d` or `s` line with a non-empty `d`, the bridge sends one
  `POST <url>` whose body is exactly the `d` object. Integer values stay integers.
- **AC3** Probe alerts: on **`s` lines only**, every name in `f` → `alerts.Failure(name,
  title)`, and every name in `d` → `alerts.Success(name)`, with the unchanged rb-ems-go
  `alert.go`. With `alertAfterFailures` = 5, the alert is raised on the 5th consecutive
  snapshot with the name in `f` and ended on the first snapshot with the name in `d`.
- **AC4** Link alert: no valid line for `linkTimeoutMs` (default 3000) → one alert titled
  `"<linkTitle> probe failure"` (default linkTitle `"EMS link"`). It is ended on the next
  valid line.
- **AC5** The bridge writes `{"k":"hb","v":1}*4B8E\n` every `heartbeatMs` (default 1000)
  while the port is open.
- **AC6** On a read or write error, EOF, or a missing device, the bridge closes the port and
  retries every `reconnectMs` (default 500) forever. It logs each disconnect and reconnect
  once, and never exits.
- **AC7** Invalid lines (bad CRC, non-JSON such as ESP32 ROM boot text, `v ≠ 1`, unknown
  `k`) are dropped and counted. They have no other effect.
- **AC8** A slow or unreachable RB-01 never stalls the serial reader. The POST queue is
  bounded (64), and the oldest entry is dropped when it is full (counted).
- **AC9** `make ci` in rb-ems-go stays green: `check-dup` includes `link/alert.go` and
  `link/alert_test.go`, `build-arm64` produces `ems-link`, and `package` ships the binary,
  the config, the systemd unit and the udev rule.
- **AC10 [HW]** On a Pi 5 with the node attached: values appear on the RB-01 EMS page,
  unplug ×20 / node reset ×5 recover by themselves, and unplugging for > 3 s shows the
  "EMS link" alert, which clears on replug.

## Safety assessment

- Failure effects: lost data (bridge down → no values + link alert), a stale value
  (mitigated: the node marks stale channels FAULT, and the link timeout raises an alert), or
  a false or missing alert (mitigated: unchanged `alert.go` + tests).
- Failure effect: **major**. Detected by: the link alert, systemd `Restart=always`.
- Touches decoding / scaling / framing: **no** (the bridge only relays already-scaled values).

## Architecture (rb-ems-go conventions)

New module directory `link/`, with its own `go.mod` and module path
`github.com/xiaprojects/rb-ems-go` (like the other modules):

```
link/
  main.go          flags/config, wiring
  link.go          reader, line parser, CRC, dispatcher, heartbeat, reconnect
  alert.go         EXACT copy of main/alert.go (check-dup)
  alert_test.go    EXACT copy of main/alert_test.go
  link_test.go     tests below
  config_test.go   TestShippedConfig
  ems-link.json    config
  ems-link.service systemd unit (User=pi, Restart=always, like the others)
  99-rb-ems.rules  udev rule (copied from rb-ems-esp32/tools/udev)
  Makefile
```

Update in the same commits: the root `Makefile` (test/vet/build-arm64/package/check-dup),
`AGENTS.md` (repository layout table + a `link/` kind reference + an alerts section: "link/
raises probe alerts from the node's FAULT list and an 'EMS link' alert"), and the CI.

## Detailed requirements

- **REQ-BRG-001** Config `ems-link.json`:
  ```json
  { "url": "http://localhost/setEMS", "alertUrl": "http://localhost/alert", "alertAfterFailures": 5,
    "serial": "/dev/rb-ems", "reconnectMs": 500, "heartbeatMs": 1000, "linkTimeoutMs": 3000,
    "linkTitle": "EMS link",
    "titles": { "egt1": "EGT 1", "egt2": "EGT 2", "egt3": "EGT 3", "egt4": "EGT 4",
                "cht1": "CHT 1", "cht2": "CHT 2", "cht3": "CHT 3", "cht4": "CHT 4",
                "outsidetemperature": "OAT", "batteryvoltage": "Battery voltage",
                "enginerpm": "RPM", "gearnose": "Nose gear", "gearleft": "Left gear", "gearright": "Right gear" } }
  ```
  A title missing from the map defaults to the name (alert.go behaviour).
- **REQ-BRG-002** Serial: `go.bug.st/serial` (pure Go). Mode 115200 8N1, raw. Read with a
  `bufio.Reader`, lines up to 2048 bytes (longer → discard until `\n`, counted).
- **REQ-BRG-003** Parser: strip `\r`, split at the last `*`, check the 4 uppercase hex
  digits against CRC-16/CCITT-FALSE of the prefix, then `json.Decoder` with `UseNumber()`.
  Require `v == 1` and `k ∈ {d, s, hb}`. Node heartbeats are logged at debug level, and
  `cfgErr == true` is logged as a warning once per change.
- **REQ-BRG-004** Goroutines: **reader** → bounded channel (64) → **poster** (`http.Client`
  timeout 1 s, reuse `RBEMSPostData` semantics, but the payload type is
  `map[string]json.Number` so ints stay ints). The **heartbeat writer** uses a ticker. The
  **link watchdog** uses a timer reset on every valid line.
- **REQ-BRG-005** Two `RBAlertTracker` instances: probes (threshold `alertAfterFailures`)
  and link (threshold 1, name `"emslink"`, title `linkTitle`).
- **REQ-BRG-006** Graceful stop on SIGTERM (context cancel): close the port, flush nothing.
- **REQ-BRG-007** The udev rule matches VID `303a` and the node serial number. The README
  explains how to read the serial with `udevadm info /dev/ttyACM0`.

## Tests (`link/link_test.go`, hardware-free)

| Test | AC |
|---|---|
| CRC "123456789" = 0x29B1, and the golden lines from WP02 accepted, including the `*B785` snapshot | AC1 |
| a mutated byte in each golden line → rejected, drop counter +1 | AC1, AC7 |
| fake port (`io.Pipe`) + `httptest` RB-01: a `d` line → one POST, body equal to `d` (ints stay ints) | AC2 |
| 5 snapshots with `egt3` in `f` → exactly one `/alert` raise on the 5th; a snapshot with `egt3` in `d` → end. Partial `d` lines with `f` do NOT count | AC3 |
| no lines for linkTimeout (shortened in the test) → link alert raised; next valid line → ended | AC4 |
| heartbeat bytes written on the fake port at each tick | AC5 |
| reader EOF → reopen attempted after reconnectMs; the second fake port is consumed | AC6 |
| ROM-boot-like text lines are ignored | AC7 |
| RB-01 handler sleeps 2 s → the reader keeps consuming, the queue drops the oldest | AC8 |
| `TestShippedConfig` on `ems-link.json` | AC9 |

## Hardware check [HW]

Pi 5 (RB-01 image) + DevKitC-1 running WP02 firmware. Install the package, the udev rule
and the systemd unit. Then: EMS page values, unplug/replug ×20, node reset ×5, the link
alert after > 3 s unplugged, and a probe alert by removing one MAX31856 module.

## Process (in rb-ems-go)

- [ ] Requirement (rb-ems-go issue) · [ ] Architecture (AGENTS.md) · [ ] Implementation ·
  [ ] Automation test · [ ] Hardware check · [ ] Deploy (OTA counter bump)
