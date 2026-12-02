# WP07: WiFi link (HTTP /setEMS + /alert) and failover [L2]

**Issue title:** `WiFi link: POST /setEMS + probe alerts, failover behind USB`
**Priority:** L2 · **Depends on:** WP02 (link_manager), WP03/WP04 (send rules)

## Requirement

When the USB link is unhealthy, the node must deliver its readings to RB-01 over WiFi using
the **existing rb-ems-go REST contract** (`POST /setEMS`, `POST /alert`), so that RB-01
needs no bridge on this path. When USB is healthy again, WiFi must stop posting
(`linkMode: "failover"`). With `linkMode: "all"`, both links post.

## Acceptance criteria

- **AC1** The link policy (pure function) matches §Tests-1 for every combination of mode
  and link health.
- **AC2** HTTP payload: a canonical JSON object `{"name":value,…}`, ascending `ch`, floats
  `%.3f`, ints `%d`, OK channels only. It matches the golden in §Tests-2.
- **AC3** While WiFi is the active link: every 1000 ms the node POSTs all OK channels except
  RPM. RPM is POSTed on its own (`{"enginerpm":n}`) whenever `ems_rpm_should_send` is true
  (WP04 AC6), checked every 250 ms. A failed POST does not mark RPM as sent.
- **AC4** The alert tracker is a 1:1 port of rb-ems-go `alert.go` and passes every case of
  §Tests-3. It is fed once per second, while WiFi is active, for TC and ADC channels: FAULT →
  `failure`, OK → `success`.
- **AC5** When WiFi stops being the active link (USB healthy again), every alert the node
  has open is ended (best effort, one attempt each). The bridge then owns the alerts.
- **AC6** Every HTTP request has a 1000 ms timeout. An unreachable RB-01 never blocks any
  task except `link_wifi`, and `link_wifi` keeps feeding the TWDT.
- **AC7** WiFi health = the last POST returned 200 within 3000 ms. It is reported in the
  USB heartbeat `wifi` field.
- **AC8** STA reconnects automatically with exponential back-off from 1 s to 30 s.
- **AC9 [HW]** Unplug USB → values on RB-01 via WiFi within 5 s. Replug → WiFi stops
  posting within 3 s (RB-01 access log). Probe alert works over WiFi (remove a MAX31856 module).
- **AC10 [HW]** With USB healthy and `wifi.enabled: true`, sensor task periods are unchanged
  (±5 ms) by WiFi activity.
- Always: no new keys. The alert titles are `"<title> probe failure"`, as in rb-ems-go.

## Safety assessment

- Failure effects: lost data during failover (detected: link alert from the bridge), or
  duplicate or orphaned alerts during a handover (mitigated by AC5; residual risk: a short
  duplicate alert while both trackers see the fault, accepted and documented).
- RF in the cockpit: WiFi is off unless `wifi.enabled`, and the default config ships it disabled.
- Failure effect: **minor** (backup path). Touches decoding: **no**.

## Architecture

- `ems_core/ems_linkpolicy.c`:
  `bool ems_link_should_send(ems_link_mode_t mode, ems_link_t link, const bool healthy[3])`.
- `ems_core/ems_alert.c`: the tracker (00-architecture §4.5) with fixed-size probe state
  (`EMS_MAX_CH`).
- `ems_core/ems_proto.c`: `ems_proto_http_payload`, plus the alert bodies
  (`{"Type":13,"Title":"…","Active":true}`, `{"Id":n,"Active":false}`, titles JSON-escaped).
- `components/ems_link/link_wifi.c`: `nvs_flash_init`, `esp_netif`, `esp_wifi` STA
  (`WIFI_PS_NONE`), `esp_http_client` (keep-alive, 1 s timeout), and the `link_wifi` task.

## Detailed requirements

- **REQ-LNK-010** Policy:
  - `mode == ALL` → send on every enabled link.
  - `FAILOVER` → USB always sends (when connected). WiFi sends iff `!healthy[USB]`. BLE
    sends iff `!healthy[USB] && !healthy[WIFI]`.
  - WiFi health in this rule is the WiFi *association* state, so WiFi can be chosen before
    its first successful POST.
- **REQ-ALR-001** `ems_alert_derive_url(alert_url, data_url)`:
  - If `alert_url` is non-empty, use it.
  - Otherwise parse `data_url` (scheme://host[:port]/path[?q][#f]). If the host is
    non-empty, return `scheme://host[:port]/alert`. Otherwise "" and the tracker is disabled.
- **REQ-ALR-002** `threshold <= 0` → the tracker does nothing (no HTTP at all).
- **REQ-ALR-003** `failure(i, name, title)`:
  - `failures = min(failures + 1, threshold)`. If open or `failures < threshold` → return.
  - Title = (`title` empty ? `name` : `title`) + `" probe failure"`.
  - POST the raise body. Transport error, status ≠ 200, or a 200 without `Id` → not raised,
    and it is retried on the next failure. Otherwise `open = true; id = Id`.
- **REQ-ALR-004** `success(i, name)`:
  - A probe never seen → return. Otherwise `failures = 0`. If not open → return.
  - POST the end body. Transport error, or a status other than 200 and 404 → stay open, and
    retry on the next success. Otherwise `open = false; id = 0`.
- **REQ-ALR-005** No keep-alive is sent while an alert stays open.
- **REQ-WIFI-001** Credentials come from config `wifi.ssid` / `wifi.psk`. An empty ssid
  means the link is not started, even if enabled, with a warning.
- **REQ-WIFI-002** The `link_wifi` task is created only when `wifi.enabled`. Its tick is
  250 ms. It POSTs only when `ems_link_should_send(LINK_WIFI)` is true.

## Tests (host)

**1. Policy** (`test_linkpolicy.c`), FAILOVER (healthy = [USB, WIFI, BLE]):

| healthy | USB | WIFI | BLE |
|---|---|---|---|
| [1,1,1] | send | — | — |
| [1,0,0] | send | — | — |
| [0,1,x] | send* | send | — |
| [0,0,1] | send* | — | send |
| [0,0,0] | send* | — | send |

\*USB still writes when a host is connected. ALL → every link sends.

**2. HTTP payload golden:** items `{0 egt1 712.5 F OK}`, `{2 egt3 FAULT}`,
`{32 enginerpm 2450 I OK}`, `{40 gearnose 1 I OK}` →
`{"egt1":712.500,"enginerpm":2450,"gearnose":1}`.

**3. Alert tracker** (`test_alert.c`, fake post, ported from `../rb-ems-go/main/alert_test.go`):
- URL derivation:
  - `("", "http://localhost/setEMS", 3)` → `http://localhost/alert`, enabled.
  - `("", "http://10.0.0.1:8080/setEMS?x=1#f", 3)` → `http://10.0.0.1:8080/alert`.
  - `("http://rb01/custom", …)` → `http://rb01/custom`.
  - `("", "", 3)` → disabled. `("", "not a url", 3)` → disabled.
  - Threshold 0 or −1 → disabled.
- Raise and end: threshold 3, 3 failures → exactly one raise body
  `{"Type":13,"Title":"CHT 1 probe failure","Active":true}`. A 4th and 5th failure → no
  request. A success → `{"Id":<n>,"Active":false}`. Further successes → nothing.
- Intermittent: failure, failure, success, repeated ×5 → never raised.
- Title defaults to the name: `failure("oil", "")` → `"oil probe failure"`.
- Independent probes: a and b raised with Ids 7 and 8. Ending a sends Id 7 only.
- Raise answered 500 → not open. The next failure retries and succeeds.
- Raise answered 200 without Id → retried on the next failure.
- End answered 500 → still open. The next success, answered 404 → closed.
- Transport error → no crash, no state change except the counters.
- Disabled tracker → the fake post is never called.

**4. RPM send integration:** the WiFi scheduler calls `ems_rpm_should_send` and marks sent
only on 200 (fake http).

## Hardware check [HW]

Pi 5 RB-01 with its WiFi AP. Node with `wifi.enabled: true` and the AP credentials. Run the
AC9 sequence while watching RB-01's access log and EMS page. Check AC10 from the UART0 log
timestamps.

## Process

- [ ] Requirement · [ ] Architecture · [ ] Implementation · [ ] Automation test ·
  [ ] Hardware check · [ ] Deploy
