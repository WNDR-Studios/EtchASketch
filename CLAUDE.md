# CLAUDE.md

Guidance for Claude Code (and humans) working in this repository: firmware for the **giant LED handwheel exhibits** plus the **TouchDesigner** project that renders the final show.

> Fill in the project's real name at the top of this file once decided — using a placeholder for now.

---

## 1. Project Overview

- **2 exhibits**, each with **2 rotating wheels** (4 wheels total).
- Each wheel is rimmed with **7 flexible P5 HUB75 LED panels** (64×32px each, ~2,240mm circumference / ~713mm diameter). See `docs/hardware/LED-Panel-Reference.md`.
- Each wheel carries its own **ESP32-Trinity** driving the 7 panels directly (HUB75/I2S-DMA) and reading an onboard **GY-521 (MPU6050) IMU** to sense rotation.
- Rotation + status data crosses the wheel's rotating joint over a **4-wire slip ring** (V+, GND, RS-485 A, RS-485 B) to a **Teensy 4.1 hub** — one hub per exhibit, serving both of that exhibit's wheels.
- **LED panel data itself never crosses the slip ring** — it's generated on-wheel by the Trinity. Only power and RS-485 telemetry cross the joint. (This resolves the "confirm slip-ring plan" open item in the hardware brief.)
- Each hub aggregates both wheels' data and sends **USB MIDI** to a PC running **TouchDesigner**, which drives the actual visual/audio show.
- This repo contains: all wheel firmware, all hub firmware, and the TouchDesigner project — kept together so protocol changes on one side are easy to keep in sync with the other.

Full hardware specs live in `docs/hardware/` (mirrors the two reference docs already in the project). This file is about *how the repo is organized and built*, not the hardware spec itself — don't duplicate numbers here, link to them.

---

## 2. Repo Layout

```
/
├── CLAUDE.md
├── README.md
├── .gitignore
│
├── firmware/
│   ├── wheel/                          # ESP32-Trinity sketches (on-wheel)
│   │   ├── StaticPanelDemo/
│   │   │   └── StaticPanelDemo.ino
│   │   ├── GyroBringUp/
│   │   │   └── GyroBringUp.ino
│   │   ├── GyroReactiveAnimation/
│   │   │   └── GyroReactiveAnimation.ino
│   │   └── WheelController/            # production sketch: gyro -> animation -> RS-485
│   │       └── WheelController.ino
│   │
│   ├── hub/                            # Teensy 4.1 sketches (per exhibit)
│   │   ├── RS485BenchTest/
│   │   │   └── RS485BenchTest.ino
│   │   └── HubController/              # production sketch: RS-485 in -> USB MIDI out
│   │       └── HubController.ino
│   │
│   └── libraries/                      # shared code, Arduino-library format (see §5)
│       └── WheelBus/
│           ├── library.properties
│           ├── WheelBus.h
│           └── WheelBus.cpp
│
├── touchdesigner/
│   ├── HandwheelShow.toe
│   ├── media/                          # video/image/audio assets referenced by the .toe
│   ├── components/                     # exported/backed-up .tox components
│   └── notes/
│       └── midi-mapping.md             # canonical MIDI map, see §8
│
├── docs/
│   ├── hardware/
│   │   ├── LED-Panel-Reference.md
│   │   └── wheel-hardware-brief.md
│   └── wiring/                         # wiring diagrams / photos as they're produced
│
└── tools/                              # any bench/calibration scripts (Python, etc.)
```

**Rule of thumb:** if it's code that gets uploaded to a board, it lives under `firmware/`, organized by *which board it runs on* (`wheel/` = Trinity, `hub/` = Teensy), never mixed in one sketch folder. If it's the show itself, it lives under `touchdesigner/`.

---

## 3. Hardware Summary (see docs/hardware/ for full detail)

| Item | Spec |
|---|---|
| Panel | P5, SMD2121, 64×32px, 320×160mm, HUB75, 1/16 scan |
| Wheel | 7 panels/wheel, ~713mm diameter |
| Wheel driver | ESP32-Trinity (HUB75 I2S-DMA + onboard GY-521/MPU6050 add-on slot) |
| Wheel PSU | Mean Well LRS-150-24 (24V) → 20A/300W buck → 5V for panels |
| Rotating joint | 4-wire capsule slip ring (V+, GND, RS-485 A/B) |
| Hub | Teensy 4.1, one per exhibit, serves 2 wheels |
| Hub → PC | USB MIDI |
| Show engine | TouchDesigner |

---

## 4. Firmware Environment & Setup

### 4a. ESP32-Trinity (wheel boards)
- Reference: [esp32trinity.com](https://esp32trinity.com/) / [GitHub](https://github.com/witnessmenow/ESP32-Trinity)
- Arduino IDE board: **ESP32** core installed, board = "Wemos D1 Mini ESP32" (works fine even though it's not literally that board). If upload fails, drop upload speed to `115200`.
- Driver: **CH340** USB-UART — install if not already present.
- **Before programming:** make sure the Trinity's "Diode Bypass" jumper is *removed* (USB-C powering the matrix panel must be disabled while flashing, or you risk the PC's USB port).
- **If upload fails with `Wrong boot mode detected (0x13)`:** tap RST once while the IDE shows "Connecting..." — the onboard auto-reset circuit doesn't reliably time the EN pulse against DTR on its own, but a manual RST press during that window reliably lands the chip in download mode. No BOOT button exists on this board; this is the workaround.
- Required libraries (Library Manager):
  - `ESP32-HUB75-MatrixPanel-I2S-DMA` (search "ESP32 HUB75 MATRIX")
  - `Adafruit GFX`
  - `FastLED` (used by some animation examples)
  - IMU: `Adafruit MPU6050` + `Adafruit Unified Sensor` (standardized choice — use this on every wheel sketch that touches the IMU, don't mix in I2Cdevlib)

### 4b. Teensy 4.1 (hub boards)
- Arduino IDE + **Teensyduino** add-on installed (separate board package from the ESP32 core — this is exactly why wheel and hub sketches can never accidentally collide during upload; they target completely different board definitions and ports).
- USB Type: set to **"Serial + MIDI"** (or "MIDIx4" if you want per-wheel MIDI ports) in Tools → USB Type, once we reach Phase 5.
- No special driver needed on Mac/Linux; Windows may need the Teensy driver from PJRC if not already installed.

---

## 5. Sketch Organization Rules (no upload conflicts)

Arduino enforces one hard rule that we lean on: **a sketch is a folder, and the folder name must exactly match its main `.ino` file name.** We use that rule on purpose to keep every stage of development isolated:

1. **One board, one purpose, one folder.** Never put more than one "top-level" sketch in a folder. Additional `.ino` tabs in the *same* folder are fine only if they're truly part of the same sketch (e.g. splitting one sketch's code across `AnimationHelpers.ino` and `WheelController.ino` in the same folder) — never two independent programs.
2. Sketch folder names are descriptive, not numbered — build order is tracked by the roadmap (§11), not by filename. Keep old phase sketches in the repo as standalone bench-test tools — they stay genuinely useful for re-testing a single panel or a single IMU on the bench later.
3. **Never edit a board's currently-uploaded sketch from a different sketch's tab open in the IDE.** Since each sketch is its own folder/window, this mostly takes care of itself — just don't rename folders while a board is mid-flash.
4. **Board + port selection lives with the human, not the repo.** Because Trinity sketches target the ESP32 core and hub sketches target Teensyduino, the IDE's Board/Port menus naturally point at the right thing once you open the right folder — there's no shared board profile to misconfigure.
5. **Shared code goes in `firmware/libraries/`, never copy-pasted between sketches.** See below.

### Sharing code between sketches (protocol structs, pin maps, packet framing)
Arduino only auto-discovers libraries inside the **Sketchbook location**'s `libraries/` folder. To make `#include <WheelBus.h>` work from *any* sketch in this repo:

- In Arduino IDE: **File → Preferences → Sketchbook location** → set to this repo's `firmware/` folder.
- That makes `firmware/libraries/WheelBus/` resolve automatically from every sketch under `firmware/wheel/` and `firmware/hub/`.
- `WheelBus.h` should hold: the RS-485 packet struct/format, the `WHEEL_ID` range/type, and any shared constants (baud rate, header byte, etc.) — defined once, included on both the Trinity and Teensy side so the protocol can't drift out of sync between them.

**Toolchain decision: Arduino IDE**, not PlatformIO. The Sketchbook-location approach above is the one to use.

---

## 6. Pin Maps

### Trinity — fixed panel pins (do not reuse these)
```
R1=25  G1=26  B1=27
R2=14  G2=12  B2=13
A=23   B=19   C=5   D=17   E=18
LAT=4  OE=15  CLK=16
```

### Trinity — free/breakout pins and proposed assignment

| Pin | Shared with | Proposed use |
|---|---|---|
| 21 | SDA / add-on slot | IMU (GY-521/MPU6050) SDA |
| 22 | SCL / add-on slot | IMU (GY-521/MPU6050) SCL |
| 32 | Touch T9 | RS-485 RX (remapped HardwareSerial) |
| 33 | Touch T8 | RS-485 TX (remapped HardwareSerial) |
| 2 | Onboard LED | RS-485 DE/RE direction control (LED flicker on TX is cosmetic, harmless) |
| 34 | input-only | free / spare sensor input |
| 35 | LDR (10k pulldown) | onboard LDR, if auto-brightness wanted later |

The GY-521 physically plugs into the Trinity's dedicated add-on/IMU slot (confirmed via the official hardware page), which is why I2C lands on 21/22 by default. The RS-485 pins above are **not** the board's labeled "TX/RX" breakout — those most likely correspond to UART0, which is shared with the CH340 USB-programming interface, and would make USB debug logging and RS-485 fight over the same UART. Instead, the ESP32's UART peripheral is fully pin-remappable in software, so `WheelController` should instantiate a `HardwareSerial` on UART1 and remap it to GPIO 32/33 via `.begin(baud, config, rxPin, txPin)`. **This pin plan is a recommendation, not yet bench-verified — confirm no conflicts before wiring the MAX3485.**

### Teensy 4.1 hub — per-wheel serial assignment

| Wheel link | Teensy UART | Notes |
|---|---|---|
| Wheel A RS-485 | Serial1 | via its own MAX3485 |
| Wheel B RS-485 | Serial2 | via its own MAX3485 |
| PC | USB | Serial+MIDI (Phase 5) |
| Erase button | any free digital pin, `INPUT_PULLUP` | debounce in software |

Teensy 4.1 has 8 hardware serial ports, so both wheels get a dedicated UART each with plenty of room to spare — no multiplexing needed.

---

## 7. Per-Wheel Identity (WHEEL_ID) — decided

All 4 wheels run the **same** `WheelController` firmware — there is no per-wheel sketch folder. Identity is set with a single constant at the top of the sketch:

```cpp
// Set this before flashing each physical unit. Valid range: 1-4.
#define WHEEL_ID 1
```

- This is deliberately simple rather than clever (e.g. reading a strap pin or EEPROM-stored ID) since there are only 4 units, each flashed once and then left alone.
- `WHEEL_ID` gets included in every RS-485 packet (§8) so the hub knows which wheel a message came from, and later maps to a MIDI channel (§9).
- If units start getting reflashed often enough that this becomes error-prone (e.g. wrong ID flashed to the wrong wheel), revisit with a strap-pin or config-file approach — not worth the complexity up front.

---

## 8. Wheel ↔ Hub Protocol (RS-485) — placeholder, formalize in Phase 4

To define once we get here (in `WheelBus.h`), at minimum:
- Fixed baud rate (RS-485 twisted pair over slip ring — start conservative, e.g. 19200, and only raise it if bench testing is clean over the full slip-ring + cable run).
- A simple framed packet: header byte, `WHEEL_ID`, rotation angle / angular velocity, status/heartbeat flag, checksum.
- Poll vs push: decide whether the hub polls each wheel on a schedule or wheels push updates at a fixed rate — push-at-fixed-rate is usually simpler over half-duplex RS-485 with only 2 devices per bus.

---

## 9. Hub → TouchDesigner (MIDI) — placeholder, formalize in Phase 5

Canonical mapping lives in `touchdesigner/notes/midi-mapping.md` once defined (e.g. which CC carries wheel angle/velocity, which Note# fires on the erase button, per-wheel MIDI channel assignment for the 2 wheels per hub). Keep that file, not this one, as the source of truth once it exists — CLAUDE.md just points to it.

---

## 10. TouchDesigner Project

- Keep the working file as `touchdesigner/HandwheelShow.toe` (or the real project name once named).
- Externalize heavy media (video/audio) into `touchdesigner/media/` and reference by relative path so the project stays portable across machines.
- If components get complex, export reusable pieces as `.tox` files into `touchdesigner/components/` so they can be versioned/diffed independently of the main `.toe`.
- `.toe` files are binary — expect diffs in git to be meaningless; rely on filenames/dates or TouchDesigner's own backup mechanism for history, and treat `.tox` component exports as the more diff-friendly unit where possible.

---

## 11. Development Roadmap (Order of Operations)

- [ ] **Phase 1 — `firmware/wheel/StaticPanelDemo`**: Trinity + a single HUB75 panel, static/simple animations, no IMU, no networking. Goal: validate the diffusive panel covers look right and the basic Trinity/library setup works.
- [ ] **Phase 2 — `firmware/wheel/GyroBringUp`**: add the GY-521/MPU6050, confirm I2C bring-up and get clean rotation readings on the bench (still driving the same single test panel or none at all).
- [ ] **Phase 3 — `firmware/wheel/GyroReactiveAnimation`**: animations that actually respond to gyro/rotation data on the panel(s).
- [ ] **Phase 4 — `firmware/wheel/WheelController` + `firmware/hub/RS485BenchTest` → `HubController`**: wheel sends rotation/status data over RS-485 across the slip ring to the Teensy hub.
- [ ] **Phase 5 — `firmware/hub/HubController` (USB MIDI) + `touchdesigner/`**: hub converts incoming wheel data to MIDI over USB, TouchDesigner receives and drives the show.

Each phase's sketch should be left in place and working after you move to the next phase — they double as bench-test/diagnostic tools later (e.g. re-running `StaticPanelDemo` to isolate a bad panel from a wiring problem).

---

## 12. Open Items / Needs Verification

- [ ] Confirm the Trinity's labeled "TX/RX" breakout pins against the actual schematic (in `docs/hardware/` once pulled from the Trinity hardware repo) — needed to be sure the remapped-UART plan in §6 doesn't overlap anything.
- [ ] Weigh a panel (for rotational inertia / motor or balance planning).
- [ ] Define the RS-485 packet format (§8) once Phase 4 starts.
- [ ] Define the MIDI mapping (§9) once Phase 5 starts.
- [ ] Verify driver IC on the panel PCBs (affects `mxconfig` init settings — see color-swap note below).
- [ ] If panel colors come out swapped (common on some panel batches — usually green/blue), swap `mxconfig.gpio.b1/b2` with `g1/g2` in the panel config rather than assuming a bad panel.

*(Resolved: toolchain is Arduino IDE, wheel identity uses a single `WHEEL_ID` define across shared firmware, IMU library is Adafruit MPU6050 — see §4a, §5, §7.)*

---

## 13. Conventions

- Commit messages: prefix with the area, e.g. `wheel:`, `hub:`, `td:`, `docs:` (e.g. `wheel: fix IMU I2C address conflict`).
- Keep `docs/hardware/*.md` as the source of truth for physical specs/BOM/sourcing — don't fork numbers into this file or into code comments where they can drift.
- New bench-test sketches follow the same folder-name-matches-.ino rule and get a short header comment stating what they're for and which phase they support.
