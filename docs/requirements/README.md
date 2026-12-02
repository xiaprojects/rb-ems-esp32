# Implementation requirements: handoff

This folder is the **complete brief for implementing rb-ems-esp32**. It is written so that
an implementing agent (Claude Sonnet) or a developer can build the firmware work package
by work package, without having to rediscover any design decision.

Read in this order:

1. [/CLAUDE.md](../../CLAUDE.md): project rules (safety, pins, licence, process).
2. [00-architecture.md](00-architecture.md): repo layout, component APIs, data model,
   task model, config schema, build/test/CI. **Binding for every work package.**
3. The work packages (WP) **in numeric order**. Each one builds on the previous ones.
4. Reference only: [../PLAN.md](../PLAN.md), [../PCB.md](../PCB.md),
   [../link-protocol.md](../link-protocol.md). On a conflict, link-protocol.md wins for
   wire formats, and 00-architecture.md wins for code structure.

## Work packages

| WP | File | Priority | Depends on | Repo |
|---|---|---|---|---|
| WP00 | [WP00-scaffolding.md](WP00-scaffolding.md) | — | — | this |
| WP01 | [WP01-thermocouple-bank-a.md](WP01-thermocouple-bank-a.md) | S1 | WP00 | this |
| WP02 | [WP02-usb-link.md](WP02-usb-link.md) | L1 | WP00, WP01 | this |
| WP02B | [WP02B-rb01-bridge.md](WP02B-rb01-bridge.md) | L1 | WP02 (protocol only) | `../rb-ems-go` |
| WP03 | [WP03-adc.md](WP03-adc.md) | S2 + S5 | WP00 | this |
| WP04 | [WP04-rpm.md](WP04-rpm.md) | S3 | WP00 | this |
| WP05 | [WP05-thermocouple-bank-b.md](WP05-thermocouple-bank-b.md) | S4 | WP01 | this |
| WP06 | [WP06-discretes.md](WP06-discretes.md) | S6 | WP00 | this |
| WP07 | [WP07-wifi-link.md](WP07-wifi-link.md) | L2 | WP02 | this |
| WP08 | [WP08-ble-link.md](WP08-ble-link.md) | L3 | WP07 | this |
| WP09 | [WP09-hardening-ota.md](WP09-hardening-ota.md) | — | all | this |

> **Mapping to PLAN phases.** The second ADS1115 (PLAN phase 6) is only a config change
> and is folded into WP03. Bank B (PLAN phase 5) stays a separate WP because it has its own
> isolation acceptance criterion.

## Rules for the implementing agent

1. **One WP at a time, in order.** Do not start a WP until the previous one passes `make ci`.
2. **Issue first.** Each WP file is written so it can be the body of a GitHub issue.
   If `gh` is available and the user allows it, create the issue first:
   `gh issue create --title "<WP title>" --body-file docs/requirements/WPnn-….md --label enhancement`.
   The issue number `#N` is then used in every commit and test tag. If you cannot create
   issues, **stop and ask the user for the issue number**. Do not invent one.
3. **Commits:** architecture → implementation → tests (see
   `docs/development-process.md`, which WP00 copies from rb-ems-go). Each commit passes
   `make ci` on its own. Message format: `<Feature>: implementation #N`.
4. **Test tags:** every acceptance criterion `ACn` has at least one host test carrying the
   comment `// #N ACn  REQ-xxx-nnn` on the test function. Criteria marked
   **[HW]** can only be checked on hardware. Do not fake them. List them in the issue's
   hardware-check section for the user.
5. **Never change** decoder math, scaling, register framing, the wire protocol or the pin
   map beyond what a WP specifies. If something looks wrong, **stop and ask**. This is
   safety-critical avionics.
6. **Requirement keywords:** *shall* = mandatory. *should* = expected unless you record a
   reason in the commit message. *may* = optional.
7. **Licence header:** every new `.c`/`.h`/`.go` file starts with the AGPL-3.0 header
   (© XIAPROJECTS SRL), copied from `../rb-ems-go/main/egt.go`, with the comment syntax kept.
8. **You cannot run hardware.** "Done" for you means: `make ci` green, every non-[HW]
   AC has a passing test, the firmware builds for `esp32s3`, and the issue lists the
   [HW] checks still to do.
9. Keep `CLAUDE.md`, `docs/PLAN.md` and `docs/link-protocol.md` in sync when a WP changes
   an interface (that change goes in the WP's architecture commit).

## Requirement ID scheme

`REQ-<AREA>-<nnn>`. The areas are:

| Area | Meaning |
|---|---|
| GEN | general |
| CFG | config |
| STO | store |
| TC | thermocouples |
| ADC | ADC |
| RPM | RPM |
| DSC | discretes |
| USB | USB link |
| WIFI | WiFi link |
| BLE | BLE link |
| LNK | link manager |
| ALR | alerts |
| BRG | bridge |
| SYS | system/hardening |

IDs are stable: never renumber them, only add new ones.

## Deviations from rb-ems-go that the owner accepted (2026-12-02)

| # | Deviation | Where |
|---|---|---|
| D1 | MAX31856 configured once at boot + CR0/CR1 readback every cycle, instead of a rewrite + 200 ms sleep per read | WP01. **The owner must confirm it on the WP01 issue before merge** |
| D2 | Failed probes reported as FAULT (USB `f` list, BLE status) instead of only being omitted | WP02 |
| D3 | Discretes are resent periodically, not only on change | WP06 |
| D4 | Missing `r0` in config is a config error (rb-ems-go silently multiplies by 0) | WP00 |

## Open items (do NOT implement without owner approval)

- MAX31856 open-circuit detection (CR0 OCFAULT bits + Fault Status register 0x0F).
  rb-ems-go does not do it. Recommended as a safety improvement.
- NTC linearisation for oil temperature (a new `kind`). Today only linear `r0/r0Offset` exists.
- Ratiometric correction of oil pressure against `sensor5v`.
- CAN link (link-protocol.md §7).
