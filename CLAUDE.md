# CLAUDE.md — rb-ems-esp32 (RB-04 EMS sensor node on ESP32-S3)

Guidance for AI coding agents (and humans) working in this repository.
- **[docs/PLAN.md](docs/PLAN.md)**: roadmap, pin map, phases, accepted decisions. Read it before starting a phase.
- **[docs/PCB.md](docs/PCB.md)**: how every chip is wired (prototype + PCB), front-ends, connectors.
- **[docs/link-protocol.md](docs/link-protocol.md)**: USB / WiFi / BLE interface to RB-01.
- **[docs/requirements/](docs/requirements/README.md)**: implementation requirements, one file per work package. Start there to implement.

## Project overview

`rb-ems-esp32` is the **ESP32-S3 port of the RB-04 Engine Monitoring System sensor
layer** of the open-source **RB avionics** suite. It does the same job as the Raspberry Pi 5
daemons in the sibling repo **`../rb-ems-go`** (`ems-chtegt`, `ems-adc`, `ems-rpm`,
`ems-gpio`), as **one firmware image** on one microcontroller board:

| Function | Chip / peripheral | rb-ems-go counterpart |
|---|---|---|
| 12 × K-type thermocouples (EGT / CHT / OAT), two banks of 6 | MAX31856 (PCB) / MAX31855K (breakouts) on SPI2 + SPI3 | `main/egt.go` |
| 2 × 4-channel 16-bit ADC (oil pressure/temp, voltages) | ADS1115 on I2C0 (0x48, 0x49) | `adc/adc.go` |
| Engine RPM | PCNT hardware pulse counter | `rpm/rpm.go` |
| 3 × on/off discretes (e.g. gear switches) | GPIO inputs | `gpio/gpio.go` |

Readings go to the **RB-01** display unit (Raspberry Pi 5) over three links, in priority order:

1. **USB** (wired, the only wired link for now): ESP32-S3 native USB (USB-Serial-JTAG,
   GPIO 19/20) → Pi 5 `/dev/rb-ems`. It carries JSON lines with a CRC-16. A bridge daemon
   `ems-link` in `../rb-ems-go` turns them into `/setEMS` and `/alert`.
2. **WiFi**: the node POSTs to `/setEMS` and `/alert` directly. This is the rb-ems-go contract.
3. **BLE**: GATT notify with 8-byte binary value frames.

USB always transmits. WiFi and BLE take over on failover. CAN is a deferred future option
(GPIO 35/36/37 kept spare). Whatever the link, RB-01 ends up with the same `/setEMS` payload
keys and the same probe-failure alerts (`Type 13`) as from the Pi daemons.

> ⚠️ **Safety-critical avionics.** Be conservative. Do not change sensor decoding math,
> scaling, or SPI/I2C/GPIO framing without explicit confirmation from the user. The
> decoders are ports of `../rb-ems-go`. When in doubt, the Go code and the datasheet win.

## Highest-value reminders

- **Port, don't reinvent.** Decoding (MAX31855, MAX31856, ADS1115), linear scaling
  `value = raw * r0 + r0Offset`, RPM EMA, change detection and the alert state machine
  are 1:1 ports of rb-ems-go. Any deviation needs a decision recorded on its issue.
- **Payload keys and config field names stay compatible** with rb-ems-go
  (`name`, `title`, `kind`, `r0`, `r0Offset`, `gain_mv`, `dr_sps`, `channel`,
  `channel_neg`, `alertAfterFailures`, `alertUrl`, ...). A config written for the Pi
  should need only the bus/pin fields changed.
- **A failing probe or bus never stops the other probes or the firmware.** One FreeRTOS
  task per bus. No unbounded waits. Every bus call has a timeout. The task watchdog is on.
- **3.3 V logic only.** ESP32-S3 pins are **not 5 V tolerant**. Every signal from the
  aircraft (RPM, discretes, 12 V bus) is conditioned before it reaches a GPIO.
- **Pin map is fixed in [docs/PLAN.md §3](docs/PLAN.md#3-pin-assignment)** and mirrored
  in [docs/PCB.md §1](docs/PCB.md#1-master-pin-map). Change both together, never one.
  Never use GPIO 0/3/45/46 (strapping), 19/20 (USB data link), 26–34 (flash / not exposed),
  43/44 (UART0 console + logs). GPIO 35/36/37 are reserved spares (future CAN).
- **USB carries protocol data only.** The ESP-IDF console and logs go to UART0
  (`CONFIG_ESP_CONSOLE_UART_DEFAULT`). Never `printf` or log to USB. USB writes are
  non-blocking: drop and count, never stall a task.
- **The channel table, the USB line format and the BLE frame layout are an interface** shared with
  the RB-01 bridge. Change them only via [docs/link-protocol.md](docs/link-protocol.md)
  with a protocol version bump.
- **Preserve the AGPL-3.0 license header** (© XIAPROJECTS SRL) on every source file.
  Copy it from any `../rb-ems-go/*/*.go` file and adapt the comment syntax to C.
- **Development process (certification).** Same as rb-ems-go:
  `../rb-ems-go/docs/development-process.md` (to be copied to `docs/` in Phase 0).
  Open the issue before any commit. Make one commit per step, referring to `#N`, each passing
  `make ci`. Tag tests with `// #N ACn`.

## Toolchain & layout (target state, see PLAN Phase 0)

- **ESP-IDF v5.4.x**, C17, CMake via `idf.py`. No Arduino. Target `esp32s3`.
- **Two-layer split:** `components/ems_core` is **pure C with no ESP-IDF or FreeRTOS
  includes**. It holds decoders, chip framing over callback interfaces, scaling, RPM math,
  debounce, the alert state machine, the protocol encoders, CRC and config validation. It is
  built and tested on the host with plain CMake + Unity (`test/host/`). Everything that
  touches IDF drivers lives in the other components and stays thin.
- Exact layout, APIs and the default config: [docs/requirements/00-architecture.md](docs/requirements/00-architecture.md).

```
main/                 app_main.c: boot, config load, task start
components/
  ems_core/           PURE C (host-tested): decode, framing, scale, rpm, debounce, alert, proto, crc, config
  ems_platform/       IDF glue: SPI/I2C callbacks with bus locks, time, logging shims
  ems_store/          channel table: value/status/seq/timestamp, mutex
  ems_tc/             thermocouple bank tasks (SPI2, SPI3, manual CS)
  ems_adc/            ADS1115 task (i2c_master)
  ems_rpm/            PCNT task
  ems_discrete/       debounced GPIO task
  ems_link/           link_manager, link_usb (prio 1), link_wifi (prio 2), link_ble (prio 3)
  ems_status/         status LED, task watchdog wiring
test/host/            CMake + Unity host tests of ems_core (+ fakes)
config/ems.json       shipped default config (LittleFS image + embedded fallback)
docs/                 PLAN, PCB, link-protocol, requirements/, development-process
```

```sh
make build        # idf.py set-target esp32s3 && idf.py build
make test         # cmake -S test/host -B build-host && ctest (host, no hardware)
make fmt-check    # clang-format --dry-run -Werror on main/ components/ test/
make ci           # fmt-check test build
make flash PORT=/dev/ttyUSB0    # DevKitC "UART" port (or the native USB port with the bridge stopped)
make monitor PORT=/dev/ttyUSB0  # logs are on UART0, never on the native USB data port
```

## Conventions

- **Hardware-only execution.** On a dev box you can build and run host tests. You cannot
  exercise SPI/I2C/PCNT. Bus access goes through small interfaces (function pointers)
  so tests inject fakes and the real decoders run unchanged.
- **Decoder tests come from datasheet tables** (MAX31855, MAX31856, ADS1115), with the
  same expected values as `../rb-ems-go/*/…_test.go`. Change one only when the datasheet agrees.
- Units: °C for temperatures, volts for ADC (before scaling), RPM as integer, discretes 0/1.
- A probe that fails is **omitted** from the values (as in rb-ems-go). On USB it is listed in
  `"f"`, and on BLE it is sent with status FAULT and value NaN. It is never sent as 0.
- Some comments ported from rb-ems-go are in **Italian**. That is expected.
- Log via `ESP_LOGx` with one TAG per component. Never `printf` in drivers.
