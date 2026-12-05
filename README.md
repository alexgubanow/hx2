```
 _   _ __  __ ____
| | | |\ \/ /|___ \     two-channel belt tension meter
| |_| | \  /   __) |    for CoreXY printers
|  _  | /  \  / __/
|_| |_|/_/\_\|_____|    A · B · Δ
```

**HX2** measures the tension of both CoreXY belts (A and B) at the same time
and shows you the one number that matters most: **the difference between them (Δ)**.

```
┌────────────────────────┐
│ A        14.82 N   =   │
│ B        15.61 N   =   │
│────────────────────────│
│ Δ        -0.79 N  -5%  │
└────────────────────────┘
```

> **Status: proof of concept done.** Two ESP32-S3 dev boards with probe v1 prototypes, linked over
> BLE, with a web page for live readings and control. A Trident AWD tuned by pluck read 15–16 N on
> both belts. Accuracy against known tension, noise and battery life are not measured yet.
>
> **Web page:** https://alexgubanow.github.io/hx2/ (Chrome or Edge; Bluefy on iPhone), see [app/](app/).

---

## Why A/B balance matters on CoreXY

On a CoreXY printer, the toolhead is moved by two belts working together.
X motion is A and B turning the same way, Y motion is them turning opposite
ways. When the belts are evenly tensioned, the two motors share the load
evenly and the gantry moves square.

When A and B have different tension:

- **Skew/racking.** The tighter belt stretches less under load than the looser
  one, so the gantry twists slightly during acceleration. You get
  non-square parts, especially in diagonal moves.
- **Different resonance per axis.** Input shaper results for X and Y drift apart,
  and the shaper can't fix both well at once.
- **Inconsistent motion quality.** You see ringing, uneven corners, and
  direction-dependent artifacts.

How tight the belts are matters (within a sensible range). **Balance between the two matters more.**
Most tools measure one belt at a time, by plucking it and reading Hz or with a
single-span gauge. When you adjust belt A, belt B often shifts too (the gantry
moves, the tensioners interact), so you end up going back and forth between them.
HX2 reads both live, so you can tension and balance them together.

## How it works

```
          [load cell]──nose          nose on the far side of the belt,
               ▼                     carried by the load cell
  ════╗               ╔════
      ╚═══╗       ╔═══╝            belt, pushed in by a FIXED deflection d
   (O)    ╚═══════╝    (O)         two bearing posts on our side
  bearing             bearing
     |<───── s ─────>|
  load cell ──► HX711 ──► MCU ──► OLED
```

Each probe is a small **3-point deflection fixture** with no moving parts. You
slide it onto a belt span. Two bearing posts `s` apart sit on one face of the belt,
and a rounded nose on the load cell sits on the other face, set by the frame
geometry to push the belt in by a fixed distance `d`. The load cell measures
the force `F` the belt puts on the nose, and tension follows from geometry:

```
T = F / (2·sinθ)      sinθ = d / sqrt(d² + (s/2)²)
T ≈ F·s / (4·d)       (small-angle form)
```

The fixture sets `s`, not the printer, so the reading **doesn't depend on the
printer's belt span length**. It's the same math on a Voron, a Core One or a
Bambu-style frame, as long as the fixture fits on a free straight span.

Two probes (A and B) each have their own load cell, HX711 and ESP32-S3 board. The two
boards link over BLE, and both show A and B. A phone connects to either board over BLE
(a web page, [app/](app/)) for both readings, tare, hold, target and calibration; the boards
have no buttons. Each probe is calibrated on its own board, and the calibration is stored there.

Full derivation, error budget, and how to compare with the Hz/pluck method:
[docs/measurement.md](docs/measurement.md).

## Hardware (proposed)

| Part | Choice | Notes |
|---|---|---|
| MCU | **ESP32-S3**: dev board for the PoC, ESP32-S3-WROOM-1 module on the custom PCB | [docs/mcu.md](docs/mcu.md) |
| Power | 2 or 3× AAA through a buck-boost to 3.3 V, or USB-C | [docs/power.md](docs/power.md) |
| ADC | 2× HX711 module | one per probe/board, **inside the probe head**, 10 SPS mode |
| Sensor | 2× load cell | PoC: salvaged spoon-scale cells. Later: one documented standard cell |
| Display | OLED: 0.91" 128×32 SSD1306, I²C | white or green, no e-ink (too slow for live adjusting) |
| Probe | printed frame, 2× posts of 3× MR105ZZ bearings, printed nose sleeve on the cell | model, parameters and assembly in [cad/](cad/) |

![HX2 probe v1 (draft)](docs/img/hx2-probe-v1.png)

Rough cost: **≈ $20–35** for the electronics plus printed parts. BOM: [docs/bom.md](docs/bom.md).

## Repo layout

```
hx2/
├── README.md
├── LICENSE              MIT
├── platformio.ini       firmware build (ESP-IDF, ESP32-S3), one env for both boards
├── sdkconfig.defaults   ESP-IDF settings
├── app/                 phone page (Web Bluetooth): live readings and control
├── docs/
│   ├── measurement.md   method, math, Hz comparison, error budget
│   ├── mcu.md           ESP32-S3: PoC dev board, module on the PCB, pins
│   ├── power.md         2–3× AAA, buck-boost, battery life
│   ├── bom.md           parts list, cheap/local options, donor scales
│   ├── risks.md         assumptions & design risks, with validation tests
│   └── img/             probe renders
├── firmware/            main/ (app) + components/ (drivers, BLE), ESP-IDF
├── hardware/            wiring, schematic, later the custom PCB
├── cad/                 probe fixture models + geometry parameters
└── tools/
    └── tension.py       Hz <-> N and force <-> tension calculator
```

## Roadmap

- [x] **v0: design.** Method, MCU choice, BOM, risks, firmware, probe v1 model
- [x] **v0.1: proof of concept.** Two ESP32-S3 dev boards, each with one HX711 and an OLED, linked over BLE;
      ESP-IDF firmware, web page control, force calibration, first readings on a printer. Not measured yet
      (carried forward): noise and drift, battery current
- [ ] **v0.2: calibration rig.** A belt over a bearing with hanging masses (known tension).
      Prove that force-to-tension works and measure the stretch and bending corrections
- [ ] **v0.3: first probe.** Print and assemble probe v1 from [cad/](cad/) (fixed geometry, bearing posts, nose on the cell). Repeatability
      tests (10× reclamp, swap A↔B probes)
- [ ] **v0.4: on-printer.** Siboor Trident AWD 300. Compare with the pluck/Hz method
- [ ] **v0.5: probe family.** Probe heads for 6/9 mm belts and short spans.
      Stacked-belt (double-decker) head for Voron-style layouts
- [ ] **v0.6: custom PCB.** ESP32-S3-WROOM-1 module, buck-boost from 2–3× AAA, USB-C, HX711 connector, OLED header (one board per probe)
- [ ] **v1.0: handheld product.** Enclosure with AAA holder, power switch, auto-off, documented build
- [ ] later: show Hz-equivalent at a chosen span, logging on the phone page, built-in pluck (mic) mode
      to cross-check

## Contributing

Early days. Issues and discussion are welcome, especially belt-path
measurements from printers other than Vorons: free span length, clearance
around the belt, and how the belts are stacked.

## License

MIT for everything in this repo: firmware, tools, CAD models and exports, and
docs ([LICENSE](LICENSE)).
