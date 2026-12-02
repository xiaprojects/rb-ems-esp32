# rb-ems-esp32: hardware and PCB connection guide

How to connect every chip to the ESP32-S3. It covers the breadboard/breakout prototype
first, then the custom PCB. Pin assignments come from [PLAN.md §3](PLAN.md#3-pin-assignment)
and must stay identical in firmware, prototype and PCB.

> ⚠️ Status: **design hypothesis, not yet built.** Chip pin numbers are quoted from the
> manufacturers' datasheets as remembered at the time of writing. **Check every pin number
> against the current datasheet** before you lay out the board. Signal names (SCK, SDO,
> CS, …) are authoritative. Pin numbers are not.

## 0. Board revisions

| Rev | What | Purpose |
|---|---|---|
| **P** (prototype) | ESP32-S3-DevKitC-1-**N8** + breakout modules, hand-wired | Firmware phases 0–7 on the bench |
| **A** | Carrier PCB with the DevKitC-1-N8 plugged in on 2×22 female headers; all sensor chips, front-ends, power and the USB link connector on the carrier | First integrated board, bench + ground runs |
| **B** | ESP32-S3-WROOM-1-**N8/N16** module soldered on the board, in an enclosure | Flight candidate |

**Module rule (recommended):** use a module **without octal PSRAM** and with **3.3 V flash**
(WROOM-1-N4/N8/N16, or -N8R2 with quad PSRAM). Never use R8/R16 (octal) or the 1.8 V
"V" variants. On these modules GPIO 35/36/37 are free 3.3 V pins, kept as spares for a future CAN link. The R8 DevKitC is acceptable for prototyping, because the current map does not use 35–37.

## 1. Master pin map

| GPIO | Net name | Goes to | DevKitC-1 header pin |
|---|---|---|---|
| 12 | `SPIA_SCK` | all 6 bank-A MAX31856 SCK | J1-18 |
| 11 | `SPIA_MOSI` | all 6 bank-A SDI | J1-17 |
| 13 | `SPIA_MISO` | all 6 bank-A SDO | J1-19 |
| 10 | `CSA1` | TC-A1 CS | J1-16 |
| 14 | `CSA2` | TC-A2 CS | J1-20 |
| 4 | `CSA3` | TC-A3 CS | J1-4 |
| 5 | `CSA4` | TC-A4 CS | J1-5 |
| 6 | `CSA5` | TC-A5 CS | J1-6 |
| 7 | `CSA6` | TC-A6 CS | J1-7 |
| 8 | `I2C_SDA` | ADS1115 #1 + #2 SDA | J1-12 |
| 9 | `I2C_SCL` | ADS1115 #1 + #2 SCL | J1-15 |
| 15 | `RPM_IN` | RPM front-end output | J1-8 |
| 16 | `DISC1` | discrete 1 front-end | J1-9 |
| 17 | `DISC2` | discrete 2 front-end | J1-10 |
| 18 | `DISC3` | discrete 3 front-end | J1-11 |
| 42 | `SPIB_SCK` | all 6 bank-B SCK | J3-6 |
| 41 | `SPIB_MOSI` | all 6 bank-B SDI | J3-7 |
| 40 | `SPIB_MISO` | all 6 bank-B SDO | J3-8 |
| 39 | `CSB1` | TC-B1 CS | J3-9 |
| 38 | `CSB2` | TC-B2 CS | J3-10 |
| 1 | `CSB3` | TC-B3 CS | J3-4 |
| 2 | `CSB4` | TC-B4 CS | J3-5 |
| 47 | `CSB5` | TC-B5 CS | J3-17 |
| 21 | `CSB6` | TC-B6 CS | J3-18 |
| 37 / 36 / 35 | `SPARE37/36/35` | test pads (future CAN) | J3-11 / 12 / 13 |
| 48 | `LED_STATUS` | status LED (DevKitC v1.0 on-board WS2812) | J3-16 |
| 19 / 20 | `USB_DN` / `USB_DP` | J5 USB link to RB-01 (Pi 5) | DevKitC native "USB" port |
| 43 / 44 | `U0TXD` / `U0RXD` | console/log header | J3-2 / J3-3 |
| 0 | `BOOT` | boot button (Rev B), on-board on DevKitC | J3-14 |
| EN | `EN` | reset RC + button (Rev B) | J1-3 |
| 3, 45, 46 | — | **not connected** (straps) | |

DevKitC-1 header order (Espressif user guide, check it for your board revision):

```
J1 (left):  1 3V3 · 2 3V3 · 3 RST/EN · 4 IO4 · 5 IO5 · 6 IO6 · 7 IO7 · 8 IO15 · 9 IO16 · 10 IO17 · 11 IO18
            12 IO8 · 13 IO3 · 14 IO46 · 15 IO9 · 16 IO10 · 17 IO11 · 18 IO12 · 19 IO13 · 20 IO14 · 21 5V · 22 GND
J3 (right): 1 GND · 2 TX/IO43 · 3 RX/IO44 · 4 IO1 · 5 IO2 · 6 IO42 · 7 IO41 · 8 IO40 · 9 IO39 · 10 IO38 · 11 IO37
            12 IO36 · 13 IO35 · 14 IO0 · 15 IO45 · 16 IO48 · 17 IO47 · 18 IO21 · 19 IO20 · 20 IO19 · 21 GND · 22 GND
```

> **DevKitC-1 v1.1:** the RGB LED moved to GPIO 38. On v1.1, swap nets: `CSB2` → GPIO 48,
> LED unused. The firmware takes the CS pin from the config, so nothing else changes.

---

## 2. Prototype wiring (Rev P, breakout modules)

Power everything from the DevKitC **3V3** pin (J1-1/2, on-board LDO ~800 mA). Do not
use the breakouts' 5 V VIN input with a 3.3 V MCU.

### 2.1 Thermocouple breakouts (MAX31856 or MAX31855), ×6 per bank

| Breakout pin | Bank A | Bank B |
|---|---|---|
| VIN / 3Vo (3.3 V) | 3V3 | 3V3 |
| GND | GND | GND |
| SCK / CLK | GPIO 12 | GPIO 42 |
| SDO / DO (MISO) | GPIO 13 | GPIO 40 |
| SDI (MOSI), MAX31856 only | GPIO 11 | GPIO 41 |
| CS | 10 / 14 / 4 / 5 / 6 / 7 | 39 / 38 / 1 / 2 / 47 / 21 |
| DRDY, FLT (MAX31856) | not connected | not connected |
| T+ / T− | thermocouple (yellow = +, red = − on ANSI K wire) | |

- Wire each bank as a **daisy-chained bus** (SCK, MISO, MOSI shared) with one CS wire per
  breakout. Keep each bank under ~30 cm on the breadboard.
- Add a **10 kΩ pull-up from each CS to 3V3**. This keeps every chip deselected while the
  ESP32 boots with floating pins.
- Add a **100 kΩ pull-down on each MISO line**, so a missing chip reads `0x00…`. The
  firmware reports that as "chip not responding", as in rb-ems-go.

### 2.2 ADS1115 breakouts

| Breakout pin | ADS1115 #1 (0x48) | ADS1115 #2 (0x49) |
|---|---|---|
| VDD | 3V3 | 3V3 |
| GND | GND | GND |
| SCL | GPIO 9 | GPIO 9 |
| SDA | GPIO 8 | GPIO 8 |
| ADDR | **GND** → 0x48 | **VDD** → 0x49 |
| ALRT | n.c. | n.c. |
| A0–A3 | analog inputs, **0…3.3 V max** | |

Most breakouts already carry 10 kΩ I2C pull-ups. With two boards that gives 5 kΩ, which is
fine. Remove the extras if you add more than three.

### 2.3 RPM, discretes, USB link on the prototype

- **RPM:** signal generator (3.3 V square wave) straight to GPIO 15 for firmware work. The
  engine pickup goes **only** through the front-end of §6.
- **Discretes:** a push-button from GPIO 16/17/18 to GND (internal pull-up enabled in firmware).
- **USB link:** cable from the DevKitC-1 **"USB"** (native) port to a Pi 5 USB-A port →
  `/dev/ttyACM0` (install the udev rule from link-protocol.md §6 for `/dev/rb-ems`). For logs,
  use the DevKitC **"UART"** port to a PC at the same time (`idf.py monitor`).

---

## 3. Power supply (Rev A/B)

Input range **9–32 V**, so the same board works on 14 V and 28 V aircraft.

```
J1.+BUS ─ F1 ─┬─ Q1 reverse-polarity ─┬─ D1 TVS ─ L1/C LC filter ─ U1 buck 5V ─┬─ D3 ─ +5V ─┬─ U2 LDO ─ +3V3
 (fuse 1A     │  P-MOSFET, Vds ≥ 60 V │  SMBJ33A                    LMR36006  │            │  AP7361C-33E
  ATO ext.    │  12 V Zener gate clamp│  (to GND)                   (≤60 V in)│            │  (SOT-223, 1 A)
  or polyfuse)│                       └─ R_BAT 100k/10k divider → ADS#1 AIN2   │            └─ F2 polyfuse 100 mA ─ +5V_SENSOR
              └─────────────────────────────────────────────────── USB VBUS ─ D4 ┘
```

| Ref | Part (suggestion) | Notes |
|---|---|---|
| F1 | 1 A fuse or 750 mA PTC | the aircraft side also has a breaker |
| Q1 | P-MOSFET, Vds ≥ 60 V, Rds < 100 mΩ (or LM74700-Q1 ideal diode + N-FET) | reverse-battery protection |
| D1 | SMBJ33A unidirectional TVS | covers load dump on 28 V systems; parts after it rated ≥ 60 V |
| L1, C | 10 µH + 2× 10 µF/100 V ceramic + 47 µF/63 V electrolytic | input filter, damped |
| U1 | TI LMR36006 (-Q1), 4.2–60 V in, 5 V / 0.6 A out | follow the datasheet layout exactly |
| D3, D4 | Schottky (SS14) | OR-ing: board 5 V and USB VBUS, no backfeed |
| U2 | AP7361C-33E or equivalent 1 A LDO | 3.3 V for MCU + sensors, 10 µF in/out |
| F2 | 100 mA PTC | ratiometric sensor excitation, short-proof |

**Budget:**
- 3V3 rail: ESP32-S3 ≤ 350 mA peak (WiFi TX), 12× MAX31856 ≈ 12 × 2 mA, 2× ADS1115 < 1 mA,
  LED 5 mA. That is ~400 mA peak and ~120 mA typical.
- 5V rail: 3V3 rail + sensor excitation ≤ 100 mA, ~550 mA peak.
- From a 14 V bus: < 0.3 A.

**Rev A:** the carrier makes **+5V** and feeds the DevKitC **5V pin (J1-21)**. The carrier's
3.3 V parts use the DevKitC **3V3 pin**, so there is one 3.3 V rail and no back-powering.
U2 is not fitted on Rev A.

## 4. ESP32-S3 module support (Rev B only; the DevKitC has these on board)

- **Decoupling:** 22 µF + 0.1 µF at the module 3V3 pin. Place 0.1 µF as close as possible.
- **EN:** 10 kΩ pull-up to 3V3 + 1 µF to GND (power-on delay), plus reset push-button to GND.
- **GPIO0 (BOOT):** 10 kΩ pull-up + push-button to GND. Hold it at reset to enter the bootloader.
- **GPIO45, GPIO46:** leave **unconnected**. Their internal pull-downs select 3.3 V flash
  and normal boot. Pulling GPIO45 high selects 1.8 V flash, and the module does not boot.
- **GPIO3:** unconnected (JTAG source strap).
- **GPIO43/44:** test pads only (UART0 boot log).
- **Antenna:** module antenna at the board edge, **no copper (all layers) under or in front
  of the antenna** (keep-out per the WROOM-1 datasheet). Use a plastic window if the
  enclosure is metal, or the WROOM-1**U** variant with an external antenna on a bulkhead
  SMA (better in a metal panel).

## 5. Thermocouple banks (12× MAX31856)

The PCB fits **MAX31856** (TSSOP-14) on all 12 channels. It takes grounded or ungrounded
probes, and K/J/T types, from the config. The firmware still supports MAX31855 for breakouts.

### 5.1 Per channel (×12)

Connect by signal name. Check the pin numbers in the MAX31856 datasheet.

| MAX31856 signal | Connection |
|---|---|
| AVDD, DVDD | +3V3, each with 0.1 µF to GND at the pin |
| GND (AGND/DGND) | ground plane |
| SCK | `SPIx_SCK` |
| SDI | `SPIx_MOSI` |
| SDO | `SPIx_MISO` |
| CS | `CSxn` + **10 kΩ pull-up to 3V3** |
| T+ | thermocouple + via the input filter below |
| T− | thermocouple − via the input filter below |
| BIAS | to **T−**, as in the datasheet typical application circuit |
| DRDY, FAULT | not connected (optional test pads). The firmware polls the registers |

**Input filter and protection** (per datasheet guidance, values to confirm on the bench):

```
connector T+ ──[FB 600Ω@100MHz]──┬────────── T+ (chip)
                                 = C_diff 10 nF C0G (T+ to T−, close to the chip)
connector T− ──[FB 600Ω@100MHz]──┴────────── T− (chip)
            └── ESD diode array (low-capacitance, e.g. TPD2E2U06) to GND, at the connector
```

### 5.2 Per bank (×2)

- **Series resistors 33 Ω** on SCK and MOSI at the MCU end, and on MISO at the end of the
  chip chain. These damp ringing on the shared bus.
- **100 kΩ pull-down on MISO**, so a missing or dead chip reads all zeros and the firmware
  detects it.
- **10 µF bulk** cap per bank on +3V3.
- Route each bank as one bus: SCK/MOSI/MISO as a daisy chain with short stubs, in a separate
  board zone. Bank A goes next to connector J2, bank B next to J3.

### 5.3 Cold junction: the most important layout rule

The MAX31856 measures **its own die temperature** as the cold junction. The real cold
junction is where the thermocouple wire meets copper: the **connector**. They must be at the
same temperature:

- Place each chip **≤ 10 mm from its connector pins**, with an unbroken copper pour (top +
  bottom, stitched) under connector and chips: an **isothermal zone**.
- Keep the **buck converter, LDO and ESP32 module ≥ 30 mm away**. Separate
  the TC zone with a routed slot or a copper-free gap, so heat does not flow in.
- No high-current traces through the TC zone.
- Validation: with all probes in one ice bath, all 12 channels must agree within ±2 °C
  after warm-up (CPU at full load, WiFi on).

## 6. ADS1115 ×2

| ADS1115 signal (MSOP-10) | #1 (0x48) | #2 (0x49) |
|---|---|---|
| VDD | +3V3 + 0.1 µF | +3V3 + 0.1 µF |
| GND | AGND | AGND |
| SCL / SDA | `I2C_SCL` / `I2C_SDA` | same |
| ADDR | GND | VDD |
| ALERT/RDY | n.c. (test pad) | n.c. (test pad) |

- **I2C pull-ups:** one pair only, 4.7 kΩ to 3V3, near the MCU.
- **Absolute input limit:** every AINx must stay within **GND − 0.3 V … 3.3 V + 0.3 V**,
  whatever the PGA gain.

### 6.1 Analog input front-end (×8, identical footprint, values per channel)

```
connector ─┬─[R_TOP]─┬─[1 kΩ]─┬──── AINx
           │         │        = 100 nF to AGND
       [R_PU, DNP]  [R_BOT]   └─ BAT54S clamp to 3V3 / AGND
           │         │
        VREF 3V3    AGND
```

| ch | Default use | R_PU | R_TOP | R_BOT | Notes |
|---|---|---|---|---|---|
| #1 AIN0 | oil pressure, ratiometric 0.5–4.5 V | DNP | 10 kΩ | 20 kΩ | ×0.667 → 3.0 V max. Use gain 4096. `r0` recomputed |
| #1 AIN1 | oil temperature (NTC, e.g. Rotax) | 1 kΩ 0.1 % | 0 Ω | DNP | NTC to GND. Curve from the sensor datasheet |
| #1 AIN2 | battery voltage | DNP | 100 kΩ 0.1 % | 10 kΩ 0.1 % | ×1/11 → 32 V = 2.9 V. `r0 = 11.0` |
| #1 AIN3 | +5V_SENSOR monitor | DNP | 10 kΩ | 10 kΩ | ratiometric correction for AIN0 |
| #2 AIN0–3 | spare (fuel pressure, fuel level, current shunt amp, …) | DNP | 0 Ω | DNP | populate per installation |

The 1 kΩ series resistor + clamp limits fault current into the chip. Its error is < 0.2 %
even at the 0.256 V range (input impedance ≈ 710 kΩ). The 100 nF gives τ = 0.1 ms, much
faster than the 8 SPS conversion.

`+5V_SENSOR` (fused, F2) and AGND go to connector J4 as excitation for the sensors.

## 7. RPM front-end

The engine signal can be a low-voltage trigger coil, a 12 V tach output, or (worst case) a
**magneto P-lead (hundreds of volts)**. It must reach GPIO 15 as a clean 3.3 V square wave.

```
J1.RPM+ ─[R_IN1]─[R_IN2]─┬──►|── H11L1 LED anode
                         └──|◄── 1N4148 antiparallel (reverse protection)
J1.RPM− ─────────────────────── H11L1 LED cathode

H11L1 (Schmitt-trigger opto): VCC=3V3 (+0.1 µF), GND, OUT (open collector) ─┬─ 4.7 kΩ to 3V3
                                                                              ├─ 100 Ω ── GPIO15 (RPM_IN)
                                                                              └─ 1 nF to GND
```

| Signal source | R_IN1 + R_IN2 (two in series, each rated for the voltage) |
|---|---|
| Low-voltage pickup / trigger coil (5–30 V peaks) | 2 × 560 Ω |
| 12 V tach output (square wave) | 2 × 2.2 kΩ |
| Magneto P-lead | 2 × 47 kΩ, 1 W, ≥ 500 V rated (MELF / pulse-withstanding) |

- **Safety:** a fault in this circuit must **never load or ground the P-lead**, because that
  would stop the magneto. Use two resistors in series (single-fault tolerant), add **no TVS
  or capacitor to ground on the P-lead side**, and keep creepage ≥ 2.5 mm.
- The opto isolates the engine ground from the logic ground.
- The output is **inverted** (pulse → low). PCNT counts the falling edge, set in the config.
  Glitch filter ~1 µs.
- Confirm the pickup type and pulses per revolution (`ppr`) from the engine documentation
  before choosing R_IN.

## 8. Discrete inputs (×3)

```
J1.DISCn ─[4.7 kΩ]─┬─[100 Ω]── GPIOn (16/17/18)
                   ├─ 100 nF to GND
                   ├─ BAV99 clamp to 3V3 / GND
                   └─ JPn: 10 kΩ to 3V3 (default, switch-to-GND, active low)
                           or 10 kΩ to GND (switch-to-+BUS, active high)
```

- Up to +32 V on the input is safe: (32 − 3.6) V / 4.7 kΩ ≈ 6 mA into the clamp.
  Check that the 3V3 rail can sink it. Otherwise use a 3.6 V Zener per channel.
- Firmware: sample every 20 ms, accept a change after 3 equal samples, `activeLow` from config.
- **Option for isolation:** PC817 opto per channel (input 2.2 kΩ from +BUS through the
  switch), output to GPIO with a pull-up.

## 9. CAN: future option, not fitted

The wired link is **USB only** for now (decision 2026-12-02). GPIO 35/36/37 are brought to
**test pads** (`SPARE35/36/37`) so a later revision can add a CAN transceiver
(TJA1051T/3: TXD←37, RXD→36, S←35 with pull-up, common-mode choke, ESD, split termination).
See [link-protocol.md §7](link-protocol.md#7-future-option-can-not-in-scope-now).

## 10. USB: wired data link to RB-01 (Pi 5)

USB carries the flight data to RB-01, so it is designed as a flight interface, not a
convenience port.

```
J5 (JST-GH 4-pin, locking)          board
 1 VBUS ──[USBLC6 VBUS]── D4 Schottky ── +5V   (bench power only; the aircraft bus is the main supply)
 2 D−   ──[USBLC6]──┬─ CMC (DLW21SN, 90 Ω) ─┬─ [optional ADuM3160 isolator] ── GPIO19 (USB_DN)
 3 D+   ──[USBLC6]──┘                       └─                               ── GPIO20 (USB_DP)
 4 GND  ── GND
```

| Item | Requirement |
|---|---|
| Connector J5 | **JST-GH 1.25 mm 4-pin, locking** (SM04B-GHS-TB). Pin 1 VBUS, 2 D−, 3 D+, 4 GND |
| Harness | Twisted-pair USB cable, ≤ 1.5 m, JST-GH → USB-A male into the Pi 5. Secure the USB-A plug at the Pi with a clamp or tie. Route only inside the panel |
| Routing | D+/D− as a 90 Ω differential pair, length-matched, no stubs, over solid GND, ≤ 50 mm from the module to J5 |
| ESD | USBLC6-2SC6 on D+/D−/VBUS, at J5 |
| EMI | Common-mode choke (Murata DLW21SN900 or similar) between the ESD and the module |
| Isolation (option) | Footprint for **ADuM3160** full-speed USB isolator (+ its isolated supply from VBUS). Fitted with 0 Ω bypass links by default. Fit it if ground-loop noise appears on the TC readings |
| Power | VBUS is OR-ed into +5V through D4 for the bench only. With the aircraft bus on, the node never depends on the Pi's USB power |
| No series resistors | ESP32-S3 USB PHY drives directly. Use 0 Ω placeholders only if the layout needs them |
| Rev P / A | The DevKitC-1 native **"USB"** port (not the "UART" port) goes to the Pi 5. The UART port is for logs on the bench |

UART0 (GPIO 43/44) carries the ESP-IDF console and logs: a 3-pin header (TX, RX, GND)
for maintenance. It is never used for flight data.

## 11. Status LED

GPIO 48 → 1 kΩ → green LED → GND (Rev B). States: slow blink = running, fast blink = no
link healthy, solid = config error. Rev P/A: DevKitC on-board WS2812 on GPIO 48 (v1.0).

## 12. Connectors (Rev A/B proposal)

**J1: Power / RPM / discretes**, Molex Micro-Fit 3.0, 2×6:

| Pin | Signal | Pin | Signal |
|---|---|---|---|
| 1 | +BUS (9–32 V) | 7 | GND (power) |
| 2 | spare (reserved CANH) | 8 | spare (reserved CANL) |
| 3 | spare | 9 | spare |
| 4 | RPM+ | 10 | RPM− |
| 5 | DISC1 | 11 | DISC2 |
| 6 | DISC3 | 12 | GND (discrete return) |

**J2: TC bank A** and **J3: TC bank B**, DB-15 female each (or 6× miniature K-type sockets):

| Pins | Channel | Pins | Channel |
|---|---|---|---|
| 1 (+) / 9 (−) | TC-x1 | 4 (+) / 12 (−) | TC-x4 |
| 2 (+) / 10 (−) | TC-x2 | 5 (+) / 13 (−) | TC-x5 |
| 3 (+) / 11 (−) | TC-x3 | 6 (+) / 14 (−) | TC-x6 |
| 7, 8, 15 | spare / shell to chassis | | |

Thermocouple wire is crimped directly to the copper DB pins. The connector is the cold
junction (see §5.3).

**J4: Analog**, Micro-Fit 3.0, 2×6:

| Pin | Signal | Pin | Signal |
|---|---|---|---|
| 1 | +5V_SENSOR | 7 | AGND |
| 2 | ADS1 AIN0 (oil pressure) | 8 | ADS1 AIN1 (oil temp) |
| 3 | ADS2 AIN0 | 9 | ADS2 AIN1 |
| 4 | ADS2 AIN2 | 10 | ADS2 AIN3 |
| 5 | +5V_SENSOR | 11 | AGND |
| 6 | spare | 12 | AGND |

Battery voltage (ADS1 AIN2) is taken on board from +BUS after F1. The 5 V monitor
(ADS1 AIN3) is internal.

**J5:** JST-GH 4-pin locking, USB link to RB-01 (§10). **J6:** 3-pin UART0 console header. **TP:** test pads for 3V3, 5V, GND, EN, GPIO0, U0TXD/U0RXD, DRDY/FAULT.

## 13. Layout rules (summary)

1. **4 layers:** L1 signals, L2 solid GND, L3 power (+5V/+3V3 pours), L4 signals. Never split L2.
2. **Zones:** power (J1, buck, LDO) | digital (module, USB) | **TC bank A** (J2) |
   **TC bank B** (J3) | analog (ADS, J4). The TC zones are thermally isolated (§5.3).
3. Follow the buck datasheet layout. Keep the hot loop tiny and far from the TC and analog zones.
4. SPI buses: matched-ish lengths, no vias in SCK where avoidable, 33 Ω series at the source.
5. Antenna keep-out at the board edge (§4).
6. **Creepage ≥ 2.5 mm** around RPM+ (P-lead voltage).
7. Mounting holes: chassis ground, connected to GND through 1 nF ∥ 1 MΩ near J1.
8. Conformal coating (except connectors and antenna) on the flight version.

## 14. Bring-up checklist (each step logged on its issue)

1. Before fitting the module: bench supply at 9 V, 14 V, 32 V and reversed (−14 V).
   Check 5 V and 3.3 V, and that nothing is damaged by reverse polarity.
2. Module: flash over USB. Check the boot log on UART0 test pads and that the straps read
   as normal boot.
3. Phase 1: bank A, 6 probes. Ice bath and boiling water. Unplug one probe: its alert is
   raised and the others are unaffected.
4. Phase 2: USB to a Pi 5. `cat /dev/rb-ems` shows CRC-tagged JSON lines. The `ems-link`
   bridge → RB-01 shows the values. Unplug and replug 20× and reset the node during traffic:
   the bridge recovers every time.
5. Phases 3–7: ADS (bench supply vs multimeter), RPM (signal generator `f·60/ppr`), bank B
   + MISO-short isolation test, ADS #2, discretes (+32 V injection, pin ≤ 3.6 V).
6. Ice-bath cold-junction test with all 12 channels, WiFi on, after 30 min of warm-up.
