# WP06: On/off discrete inputs (GPIO 16/17/18) [S6]

**Issue title:** `Discretes: 3 debounced on/off inputs, port of rb-ems-go gpio`
**Priority:** S6 · **Depends on:** WP00

## Requirement

The EMS must report 3 on/off states (default: nose, left and right gear switches) as 0/1,
debounced, on every change and periodically (deviation D3). A restarted RB-01 then learns the
current state. The key semantics follow rb-ems-go `gpio/gpio.go`.

## Acceptance criteria

- **AC1** Inputs are sampled every 20 ms. A new state is accepted after `debounce` (default
  3) consecutive equal samples. The first accepted state after boot is published.
- **AC2** Logical value = `activeLow ? !level : level`. Published as INT 0/1, status OK.
- **AC3** On a change, the value is published immediately (marked dirty → the next USB line
  ≤ 250 ms). It is also published every `resend_ms` (default 5000) when unchanged (D3).
  Over USB the 1 Hz snapshot already carries it.
- **AC4** Chatter: an input toggling every 20 ms produces **no** state change. A level held
  for 60 ms produces exactly one.
- **AC5** The internal pull-up is enabled when `activeLow`, and the pull-down when not.
- **AC6 [HW]** One transition per switch press, no chatter, over 50 presses per input.
- **AC7 [HW]** With +32 V injected at the connector through the PCB front-end
  (PCB.md §8), the GPIO pin stays ≤ 3.6 V and the reading is valid.
- Always: payload keys per config (`gearnose`, `gearleft`, `gearright`).

## Safety assessment

- Failure effects: a wrong gear indication (misleading), or a missing one. The periodic
  resend + staleness (1 s → FAULT) prevents a frozen state.
- Failure effect: **major** for retractable gear. Detected by: staleness FAULT. A GPIO read
  itself cannot fail on the ESP32, so there is no probe alert, unlike Pi line-request errors.
- Touches framing: **no**.

## Architecture

- `ems_core/ems_debounce.c`: `ems_debounce_feed` (00-architecture §4.4).
- `components/ems_discrete`: GPIO config + `disc` task (20 ms, `vTaskDelayUntil`).

## Detailed requirements

- **REQ-DSC-001** `ems_debounce_feed(d, level)`: if `level == candidate`, `count++`.
  Otherwise `candidate = level; count = 1`. When `count >= n_required` and (`!valid` or
  `candidate != stable`): `stable = candidate; valid = true;` return true.
- **REQ-DSC-002** The task publishes on `feed() == true`, and when `now − last_publish ≥
  resend_ms`. Every 1 s the task re-publishes the stable state anyway, to refresh staleness
  (it is cheap). This sets the dirty bit only if the value changed, or for the resend tick.
- **REQ-DSC-003** `gpio_config` with the input mode and the pull per AC5. Interrupts disabled.

## Tests (host, `test_debounce.c`)

| Test | AC |
|---|---|
| n=3: 1,1 → no event; 1 → event (stable 1, first valid) | AC1 |
| stable 1: 0,1,0,1,0,1… ×50 → no event | AC4 |
| stable 1: 0,0,0 → one event (stable 0); further 0s → none | AC1, AC4 |
| activeLow mapping: level 0 → value 1 | AC2 |
| resend scheduler (pure helper `ems_disc_should_publish(changed, now, last, resend_ms)`): 5000 ms unchanged → publish | AC3 |

## Hardware check [HW]

Rev P: push-buttons to GND → AC6. Rev A: front-end injection test with a bench supply at
14 V and 32 V while measuring the GPIO pin → AC7.

## Process

- [ ] Requirement · [ ] Architecture · [ ] Implementation · [ ] Automation test ·
  [ ] Hardware check · [ ] Deploy
