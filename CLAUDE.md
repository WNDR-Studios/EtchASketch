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
│   │   ├── PanelChainDemo/              # bench test: full 7-panel chain, same animation as StaticPanelDemo
│   │   │   └── PanelChainDemo.ino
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
- Arduino IDE board: **ESP32** core installed, board = "ESP32 Dev Module" (FQBN `esp32:esp32:esp32`) — matches the actual hardware, a bare ESP32-WROOM-32E module; the core doesn't split boards.txt by module revision (32/32D/32E/32U are pin/software compatible). If upload fails, drop upload speed to `115200`.
- Driver: **CH340** USB-UART — install if not already present.
- **Before programming:** make sure the Trinity's "Diode Bypass" jumper is *removed* (USB-C powering the matrix panel must be disabled while flashing, or you risk the PC's USB port).
- **If upload fails with `Wrong boot mode detected (0x13)`:** tap RST once while the IDE shows "Connecting..." — the onboard auto-reset circuit doesn't reliably time the EN pulse against DTR on its own, but a manual RST press during that window reliably lands the chip in download mode. No BOOT button exists on this board; this is the workaround.
- Required libraries (Library Manager):
  - `ESP32-HUB75-MatrixPanel-I2S-DMA` (search "ESP32 HUB75 MATRIX")
  - `Adafruit GFX`
  - `FastLED` (used by some animation examples)
  - IMU: `Adafruit Unified Sensor` (Library Manager) + `Adafruit_MPU6050_Patched` (vendored in `firmware/libraries/`, **not** the Library Manager's Adafruit MPU6050 — see below). Use the patched copy on every wheel sketch that touches the IMU, don't mix in I2Cdevlib.
- **GY-521 clone chip:** our GY-521 boards report WHO_AM_I `0x72` instead of the genuine MPU6050's `0x68` (a common clone chip on cheap breakouts — register-compatible, just a different ID byte). Upstream `Adafruit_MPU6050::begin()` hardcodes the `0x68` check with no override, so instead of patching an installed copy on every machine, this repo vendors a patched fork at `firmware/libraries/Adafruit_MPU6050_Patched/` (header/class names unchanged, files renamed to avoid colliding with an upstream Library Manager install). `#include <Adafruit_MPU6050_Patched.h>` instead of `<Adafruit_MPU6050.h>`. Build/upload with arduino-cli per §5 so this resolves — it's not optional for this project.
- **No onboard HUB75 buffering — needs an external one for a full 7-panel chain.** Trinity V1.2 (the only shipped hardware revision) drives the HUB75 output directly off unbuffered 3.3V ESP32 GPIO; there's no level-shifter/buffer IC in the BOM. The board's own maintainer confirmed this gap in [GitHub issue #4](https://github.com/witnessmenow/ESP32-Trinity/issues/4) and planned (but never shipped) a V2 with two `74AHCT541` buffers; the project's own testing notes only cover up to 4 panels. Bench-tested here (`PanelChainDemo`, see §12): a straight 7-panel chain corrupts starting at panel 4, worsening further down the chain, and is unaffected by `latch_blanking`/`clock_phase`/`i2sspeed` tuning — consistent with a 3.3V noise-margin problem, not a timing one. Fix: add an external `74AHCT245`/`74HCT245` buffer (2 needed for all 14 signal lines) between the Trinity's HUB75 header and panel 1, powered from 5V off the same rail as the panels.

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
Arduino only auto-discovers libraries inside the **Sketchbook location**'s `libraries/` folder — and that location is a single global IDE preference shared by every Arduino project on the machine, not something we want to repoint at this repo (it'd affect unrelated projects and where Library Manager installs new libraries). Instead, **build and upload with arduino-cli**, passing `firmware/libraries` as an extra library search path with each build:

```
arduino-cli compile --fqbn esp32:esp32:esp32 --libraries firmware/libraries --upload --port COM6 firmware/wheel/GyroBringUp
```

(Swap the FQBN for `teensy` boards, and the sketch path for whichever one you're building. Use `arduino-cli board list` to find the port.)

- `--libraries <path>` points at a *folder of libraries* (like `firmware/libraries/`, which holds `WheelBus/`, `Adafruit_MPU6050_Patched/`, etc.) — it's additive on top of your normal Sketchbook, so every Library-Manager-installed dependency still resolves normally. New folders added under `firmware/libraries/` later need no changes to this command.
- You can still open/edit sketches in the Arduino IDE as normal (syntax highlighting, Serial Monitor, etc.) — just do Verify/Upload via the arduino-cli command above instead of the IDE's buttons, since the IDE has no equivalent of `--libraries` without changing the global Sketchbook setting. Expect the IDE's own inline squiggles to falsely flag `firmware/libraries/` includes as unresolved — that's just the editor's IntelliSense not knowing about the CLI flag; it doesn't affect the actual build.
- A relative `#include "../../libraries/Foo/Foo.h"` does **not** work as an alternative — Arduino's build system compiles from an internal cache copy of the sketch and doesn't support climbing outside the sketch's own folder with `..`, even though it's valid C/C++ in general.
- `WheelBus.h` should hold: the RS-485 packet struct/format, the `WHEEL_ID` range/type, and any shared constants (baud rate, header byte, etc.) — defined once, included on both the Trinity and Teensy side so the protocol can't drift out of sync between them.

**Toolchain decision: Arduino IDE for editing, arduino-cli for build/upload**, not PlatformIO. `arduino-cli` (v1.5.1 confirmed installed and on PATH) shares the same Library-Manager-installed libraries as the IDE, so nothing needed reinstalling.

---

## 6. Pin Maps

### Trinity — fixed panel pins (do not reuse these)
```
R1=25  G1=26  B1=27
R2=14  G2=12  B2=13
A=23   B=19   C=5   D=17   E=18
LAT=4  OE=15  CLK=16
```

### Trinity — free/breakout pins and assignment (bench-verified via the board's EasyEDA schematic)

| Pin | Shared with | Use |
|---|---|---|
| 21 | SDA / add-on slot | IMU (GY-521/MPU6050) SDA |
| 22 | SCL / add-on slot | IMU (GY-521/MPU6050) SCL |
| 32 | GY-521 XDA (aux I2C master data, unused — no secondary I2C device on the bus) | RS-485 TX (remapped HardwareSerial) |
| 33 | GY-521 XCL (aux I2C master clock, unused) | RS-485 DE/RE direction control |
| 34 | GY-521 AD0 (I2C address select — input-only pin, can't drive output; address is actually set by the GY-521 module's own onboard pull, not this wire) | RS-485 RX (remapped HardwareSerial) |
| 2 | GY-521 INT (data-ready/motion interrupt, unused — firmware polls via `getEvent()` rather than using interrupts) | free / spare (gives up interrupt-driven gyro reads if used elsewhere later) |
| 35 | LDR (10k pulldown) | onboard LDR, if auto-brightness wanted later |

The GY-521 physically plugs into the Trinity's dedicated add-on/IMU slot, which wires up the *entire* GY-521 breakout (VCC/GND/SCL/SDA/XDA/XCL/AD0/INT), not just SDA/SCL as originally assumed — confirmed against the board's actual EasyEDA schematic. Since only SDA/SCL (21/22) are used for basic polled accel/gyro reads, XDA/XCL/AD0 were free to repurpose for RS-485; GPIO2 (INT) was left free rather than used for DE/RE, in case interrupt-driven gyro reads are wanted later. GPIO34's input-only restriction is why it's RX, not TX or DE/RE.

The RS-485 pins above are **not** the board's labeled "TX/RX" breakout — those most likely correspond to UART0, which is shared with the CH340 USB-programming interface, and would make USB debug logging and RS-485 fight over the same UART. Instead, the ESP32's UART peripheral is fully pin-remappable in software, so `WheelController` instantiates a `HardwareSerial` on UART1 and remaps it via `.begin(baud, config, rxPin, txPin)`.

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

## 8. Wheel ↔ Hub Protocol (RS-485) — formalized in `WheelBus.h`/`.cpp`

- Baud: `WHEEL_BUS_BAUD` = 19200 (conservative starting point over the slip ring — bench-verify over the full slip-ring + cable run before raising it).
- **Push-only, not polled**: the wheel transmits `WheelPacket` at a fixed rate (100ms in `WheelController`); the hub only ever receives. Simpler than polling over a 2-device half-duplex bus.
  - Wheel side: hold the transceiver's DE/RE pin enabled for transmit *permanently* (no direction switching needed) — see `WheelController.ino` (GPIO 2, held `HIGH`).
  - Hub side: tie the transceiver's DE/RE **low in hardware** (permanently receive-enabled) rather than wiring it to a Teensy GPIO at all — the hub never transmits back to a wheel.
- **`WheelPacket`** (packed struct, `WHEEL_PACKET_SIZE` bytes): `header` (`WHEEL_BUS_HEADER` = `0xAA`), `wheelId` (1-4), `angularVelocityDps` (signed float, deg/s), `status` (bit flags — `WHEEL_STATUS_HEARTBEAT` toggles every send so the hub can tell the stream is alive), `checksum` (XOR of all preceding bytes).
- `wheelBusSend()` / `wheelBusReceive()` in `WheelBus.h` are shared, `Stream`-based helpers — work identically on the Trinity's remapped `HardwareSerial` and the Teensy's `Serial1`/`Serial2`, so encoding/decoding can't drift between the two sides.
- Current bench-test stage (`WheelController` + `firmware/hub/RS485BenchTest`) sends a synthetic test waveform, not real gyro data yet — proving out the transceiver/protocol/slip-ring wiring before gyro integration lands.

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
- [ ] **Phase 1b — `firmware/wheel/PanelChainDemo`**: same animation, but driving the full 7-panel chain for one wheel (`PANEL_CHAIN=7`). Goal: confirm daisy-chain wiring/data continuity panel-to-panel across the whole assembled wheel before moving on to IMU work.
- [ ] **Phase 2 — `firmware/wheel/GyroBringUp`**: add the GY-521/MPU6050, confirm I2C bring-up and get clean rotation readings on the bench (still driving the same single test panel or none at all).
- [ ] **Phase 3 — `firmware/wheel/GyroReactiveAnimation`**: animations that actually respond to gyro/rotation data on the panel(s).
- [ ] **Phase 4 — `firmware/wheel/WheelController` + `firmware/hub/RS485BenchTest` → `HubController`**: wheel sends rotation/status data over RS-485 across the slip ring to the Teensy hub.
- [ ] **Phase 5 — `firmware/hub/HubController` (USB MIDI) + `touchdesigner/`**: hub converts incoming wheel data to MIDI over USB, TouchDesigner receives and drives the show.

Each phase's sketch should be left in place and working after you move to the next phase — they double as bench-test/diagnostic tools later (e.g. re-running `StaticPanelDemo` to isolate a bad panel from a wiring problem).

---

## 12. Open Items / Needs Verification

- [ ] Weigh a panel (for rotational inertia / motor or balance planning).
- [ ] Define the MIDI mapping (§9) once Phase 5 starts.
- [ ] Verify driver IC on the panel PCBs (affects `mxconfig` init settings — see color-swap note below).
- [ ] If panel colors come out swapped (common on some panel batches — usually green/blue), swap `mxconfig.gpio.b1/b2` with `g1/g2` in the panel config rather than assuming a bad panel.
- [ ] **External HUB75 buffer prototype built and bench-tested — root cause narrowed to cumulative chain-length signal degradation, not a 3.3V level problem. Mid-chain repeater is the next step.** (see §4a)
  - Original unbuffered finding: a full 7-panel chain corrupts from panel 4 onward, worsening down the chain. Ruled out at the time: bad panels/cables (swapped, same result), power drain (panels/board separately fed), ground topology (single buck converter, home-run wiring, all grounds bonded), and firmware timing (`latch_blanking` maxed, `i2sspeed` lowered, `clock_phase` flipped — none changed the corruption). Suspected 3.3V noise-margin problem.
  - Buffer prototype: two `SN74AHCT245` (one for the 6 color lines, one for the 4 address lines + CLK/LAT/OE), hand-soldered on perfboard, standard HUB75 pinout preserved end-to-end on both connectors, decoupling caps at both VCC pins, series damping resistors on CLK/LAT (33Ω designed, 47Ω populated). Trinity's onboard HUB75 header plugs directly into the buffer via keyed IDC — no hand-wired jumper/numbering-scheme risk there.
  - Debugging the prototype found two real wiring faults, both now fixed: (1) OE and GND swapped on the HUB75 connector (connector pin 15=OE / pin 16=GND — a different numbering scheme than the Trinity's ESP32 GPIO map in §6, where GPIO15=OE coincides but GPIO16=CLK, not GND — easy to conflate the two schemes); (2) a floating DIR pin on the data-lines buffer chip, which explained an earlier "panel 1 glitches identically regardless of every setting" symptom that didn't respond to `latch_blanking`, OE state, or anything else tried.
  - With both fixed, the buffer chip was confirmed via direct measurement to be genuinely level-shifting: CLK measured ~1.65V average on the buffer's input side and ~2.4V average on the output side while running (consistent with a real 3.3V→5V swing at the same duty cycle, not a pass-through). VCC on both buffer chips holds a solid 5.1V under running load — power sag ruled out.
  - Despite a confirmed-working buffer, the corruption pattern is nearly identical to the unbuffered case: clean through panel 3, degrading from panel 4, worst at panel 7 (white background / ghosting, worsening to random-color artifacting by panel 7). This held across panel and cable swaps. Conclusion: this was likely never primarily a 3.3V logic-level problem — a correctly functioning 5V buffer at the head of the chain doesn't fix it, which points at cumulative signal degradation (reflection/ringing and/or RC roll-off) across the full 7-panel run instead.
  - **Next step**: build a second identical buffer board and insert it mid-chain, between panel 3 and panel 4 — that's where corruption consistently starts across every test (buffered, unbuffered, swapped components) — to re-drive the signal for the back half of the chain rather than relying on one buffer for all 7 panels. This is the standard fix for this failure signature (see e.g. `hzeller/rpi-rgb-led-matrix`'s approach to long HUB75 runs); end-of-line termination was considered but is a secondary experiment, not the primary fix, since HUB75 ribbon cable has no known/controlled characteristic impedance to terminate against.
  - Still open: the address lines (A/B/C/D) and data lines (R1/G1/B1/R2/G2/B2) haven't been continuity/isolation/live-measurement checked as rigorously as CLK/OE/DIR were — a residual wiring fault on those isn't fully ruled out. Also open: whether the Trinity's own onboard HUB75 header already has ringing/overshoot on its output before the buffer sees it — the CLK measurement above confirmed amplitude scaling but not edge quality; would need a scope directly on the Trinity's raw output (nothing else connected) to check. For comparison, the same panels ran fine as a 9-panel chain on a separate Adafruit Matrix Portal S3 board — Adafruit's own docs confirm it has onboard level shifting built into a proper PCB (short, controlled trace runs), a structural difference from the bare Trinity, which per its maintainer (GitHub issue #4) has none at all.

*(Resolved: editing in Arduino IDE, building/uploading via arduino-cli; wheel identity uses a single `WHEEL_ID` define across shared firmware; IMU library is a vendored `Adafruit_MPU6050_Patched` fork (clone-chip WHO_AM_I fix); RS-485 packet format defined in `WheelBus.h`; Trinity's free/breakout pins confirmed against the actual EasyEDA schematic, including the full GY-521 add-on wiring (XDA/XCL/AD0/INT) — see §4a, §5, §6, §7, §8.)*

---

## 13. Conventions

- Commit messages: prefix with the area, e.g. `wheel:`, `hub:`, `td:`, `docs:` (e.g. `wheel: fix IMU I2C address conflict`).
- Keep `docs/hardware/*.md` as the source of truth for physical specs/BOM/sourcing — don't fork numbers into this file or into code comments where they can drift.
- New bench-test sketches follow the same folder-name-matches-.ino rule and get a short header comment stating what they're for and which phase they support.
