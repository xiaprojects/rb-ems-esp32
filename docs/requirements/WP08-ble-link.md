# WP08: BLE link (GATT notify) [L3]

**Issue title:** `BLE link: GATT service with binary value frames, last-resort failover`
**Priority:** L3 · **Depends on:** WP07 (policy)

## Requirement

When both USB and WiFi are unhealthy, the node must keep delivering readings to RB-01 over
Bluetooth LE, as specified in [link-protocol.md §5](../link-protocol.md#5-ble). BLE is the
last-resort path. It must coexist with WiFi on the shared radio without disturbing sensing.

## Acceptance criteria

- **AC1** Value frame encoding (9 bytes = `ch` + the 8-byte frame) matches the goldens in
  §Tests-1 byte for byte.
- **AC2** A notification packs `min(count, (MTU − 3) / 9)` frames. With MTU 247 that is
  27 frames. A larger set is sent as several notifications.
- **AC3** Every 250 ms the node notifies the dirty items for consumer BLE. Every 1000 ms it
  notifies a full snapshot of configured channels (FAULT as status 1 with NaN `0x7FC00000`).
- **AC4** Advertising and notifications happen only when `ems_link_should_send(LINK_BLE)`
  is true, or with mode ALL. Otherwise the node stops advertising and drops any connection
  after 10 s of not being needed.
- **AC5** BLE health = a central is connected and subscribed to Frames. It is reported in
  the USB heartbeat `ble` field.
- **AC6** The heartbeat characteristic carries the heartbeat JSON (no CRC suffix), as a
  notify at 1 Hz and on read.
- **AC7** A write of 1 byte to the RB-01 heartbeat characteristic is accepted. Any other
  length is rejected with an ATT error.
- **AC8 [HW]** With USB unplugged and WiFi off, a BLE central (nRF Connect, or the BlueZ
  test client) receives frames within 10 s, and the decoded values match the USB snapshot.
- **AC9 [HW]** WiFi + BLE both active for 1 h: no resets, sensor periods within ±5 ms,
  link drop counters stable.
- Always: no new keys. The channel table is that of link-protocol.md §2.

## Safety assessment

- Failure effect: **minor** (third path). Privacy: the data is unauthenticated and readable
  nearby (engine data only). Writes are limited to the 1-byte heartbeat, so they cannot
  change node behaviour beyond link health. Bonding is a WP09/owner decision.
- Touches decoding: **no**.

## Architecture

- `ems_core/ems_proto.c`: `ems_proto_ble_frame` + `ems_proto_ble_pack(frames, mtu, …)`.
- `components/ems_link/link_ble.c`: NimBLE host (`nimble_port_init`), GAP peripheral, GATT
  service table, `link_ble` task.
- sdkconfig additions: `CONFIG_BT_ENABLED=y`, `CONFIG_BT_NIMBLE_ENABLED=y`,
  `CONFIG_BT_NIMBLE_MAX_CONNECTIONS=1`, `CONFIG_BT_NIMBLE_ATT_PREFERRED_MTU=247`,
  `CONFIG_ESP_COEX_SW_COEXIST_ENABLE=y`.

## Detailed requirements

- **REQ-BLE-001** Device name `RB-EMS-XXXX`, where XXXX = the last 2 MAC bytes in uppercase hex.
- **REQ-BLE-002** Service `5242454d-0001-4000-8000-00805f9b34fb`. Characteristics with the
  same base and `-0002-` Frames (notify), `-0003-` Heartbeat (read, notify), `-0004-`
  RB-01 heartbeat (write without response).
- **REQ-BLE-003** Frame: `[ch][node][status][seq][type = 1][float32 big-endian]`. `seq` is
  the store's per-channel seq. NaN is the canonical `0x7FC00000`.
- **REQ-BLE-004** If a notification fails (no buffers), it is dropped and counted. It is
  never blocked on.
- **REQ-BLE-005** **Bridge side** (separate rb-ems-go issue, out of scope for this repo):
  a BlueZ client in `ems-link` that maps `ch → name`, POSTs `/setEMS`, and runs the alert
  tracker on the 1 Hz snapshot. This WP only documents the need in that issue.

## Tests (host)

**1. Frame goldens:**
- ch 0, node 4, OK, seq 7, 712.5 → `00 04 00 07 01 44 32 20 00`.
- ch 32, node 4, OK, seq 255, 2450.0 → `20 04 00 FF 01 45 19 20 00`.
- ch 2, node 4, FAULT, seq 1, NaN → `02 04 01 01 01 7F C0 00 00`.

**2. Packing:** 30 frames at MTU 247 → 2 notifications (27 + 3). MTU 23 → 2 frames per
notification.

**3. Policy reuse:** BLE sends only in rows [0,0,x] of WP07 §Tests-1 (FAILOVER).

## Hardware check [HW]

Phone with nRF Connect: connect, subscribe, check the frame bytes against the USB snapshot
→ AC8. Then the 1 h soak with WiFi and BLE both active → AC9.

## Process

- [ ] Requirement · [ ] Architecture · [ ] Implementation · [ ] Automation test ·
  [ ] Hardware check · [ ] Deploy
