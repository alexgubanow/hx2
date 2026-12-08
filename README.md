```
 _   _ __  __ ____
| | | |\ \/ /|___ \     two-channel belt tension meter
| |_| | \  /   __) |    for CoreXY printers
|  _  | /  \  / __/
|_| |_|/_/\_\|_____|    A · B · Δ
```

**HX2** measures the tension of both CoreXY belts (A and B) at the same time
and shows you what matters most: **how far apart they are**.

Each probe's 0.91" OLED shows both belts, in N, as bars against the same target:

```
┌────────────────────────────┐
│A ███████▌     |        6.1 │   far off: the bar fills from the left, the target is the mark |
│b              |███     9.9 │   close: zoomed, the bar grows from the mark (here: a bit high)
└────────────────────────────┘
```

Within ±20 % of the target the bar zooms in around the mark, and inside the target range it turns into
a frame. The phone page shows the same two readings and the difference, **A − B**.

> **Status: v1.0, a working DIY tool.** Two printed v1 probes, each with its own ESP32-S3 board inside,
> linked over BLE, with a web page for live readings and control. Each probe is calibrated with a printed
> reference strip ([how](docs/measurement.md#calibration-per-probe-stored-on-its-board)): readings
> repeat within 0.1 N, and a K1C belt read 9.9 N on the probe against 10.16 N by pluck (2.6 %).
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
                     load cell
                         │
                         ▼ nose
  ═══════════╗                     ╔═══════════   belt, over two bearing stacks
            (O)═══╗           ╔═══(O)              and pushed in between them
                  ╚═══╗   ╔═══╝                    by a FIXED deflection d
                      ╚═══╝
            |<────────── s ──────────>|

  load cell ──► HX711 ──► ESP32-S3 ──► OLED, BLE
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

Two probes (A and B) each have their own load cell, HX711, OLED and ESP32-S3 board, all inside the
probe and powered over USB-C. The two boards link over BLE, and both show A and B. A phone
connects to either board over BLE (a web page, [app/](app/)) for both readings, tare, hold, target and calibration; the boards
have no buttons. Each probe is calibrated on its own board, and the calibration is stored there.

Full derivation, error budget, and how to compare with the Hz/pluck method:
[docs/measurement.md](docs/measurement.md).

## Hardware

| Part | Choice | Notes |
|---|---|---|
| MCU | **ESP32-S3**: v1, a SuperMini board inside each probe; v2, an ESP32-S3-WROOM-1 module on the custom PCB | [docs/mcu.md](docs/mcu.md) |
| Power | v1: USB-C (a phone charger or power bank). v2: 2 or 3× AAA through a buck-boost to 3.3 V | [docs/power.md](docs/power.md) |
| ADC | 2× HX711 module | one per probe/board, **inside the probe head**, 10 SPS mode |
| Sensor | 2× load cell | v1: salvaged spoon-scale cells. v2: one documented standard cell |
| Display | OLED: 0.91" 128×32 SSD1306, I²C | any colour (the v1 probes have blue); no e-ink, too slow for live adjusting |
| Probe | printed frame, nose sleeve, cell plug and lids; 2× posts of 3× 625ZZ bearings; the HX711, OLED and ESP32-S3 inside | model, parameters and assembly in [cad/](cad/) |

Two v1 probes, printed and assembled: 3× 625ZZ per post, the white crowned nose on the load cell,
the OLED in the frame, the HX711 and ESP32-S3 under the lids.

| | |
|---|---|
| ![Probe reading a reference strip: B 8.9 N](docs/img/hx2-v1-reading.jpg) | ![Probe front, OLED showing both belts](docs/img/hx2-v1-front.jpg) |
| ![Both probes from the belt side: bearing stacks, crowned nose, lids](docs/img/hx2-v1-pair-back.jpg) | ![Probe laid down: nose on the load cell, bearing stack](docs/img/hx2-v1-open.jpg) |
| ![Belt side: the nose between the two bearing stacks](docs/img/hx2-v1-back.jpg) | ![USB-C port on the side](docs/img/hx2-v1-usb.jpg) |

Model renders and the parametric source: [cad/](cad/).

Rough cost: **about 35–55 € for a pair of probes**, plus filament. BOM: [docs/bom.md](docs/bom.md).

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
│   ├── mcu.md           ESP32-S3: v1 SuperMini, v2 module on the PCB, pins
│   ├── power.md         v2 battery power: 2–3× AAA, buck-boost, battery life
│   ├── bom.md           parts list and approximate cost
│   ├── risks.md         accuracy and limitations: what affects a reading
│   ├── hx2-strip-calibration.xlsx  strip readings -> calibration value
│   └── img/             photos and probe renders
├── firmware/            main/ (app) + components/ (drivers, BLE), ESP-IDF
├── hardware/            wiring, later the custom PCB
├── cad/                 probe fixture models + geometry parameters
└── tools/
    ├── tension.py       Hz <-> N and force <-> tension calculator
    └── strips_gcode.py  G-code for the calibration strips, from OrcaSlicer profiles
```

## Roadmap

- [x] **v0: design.** Method, MCU choice, BOM, risks, firmware, probe v1 model
- [x] **v0.1: proof of concept.** Two ESP32-S3 dev boards, each with one HX711 and an OLED, linked over BLE;
      ESP-IDF firmware, web page control, force calibration, first readings on a printer. Not measured yet
      (carried forward): noise and drift, battery current
- [x] **v0.2: calibration.** Printed reference strips instead of a hanging-mass rig: three-point bend
      model from datasheet moduli, thickness-corrected, spreadsheet for the readings
- [x] **v0.3: probe v1.** Printed and assembled from [cad/](cad/), crowned nose for a fixed load point.
      Same strip re-placed or flipped: within 0.1 N
- [x] **v0.4: on-printer.** Creality K1C, 200 mm span: probe 9.9 N, pluck 10.16 N (2.6 %)
- [x] **v1.0: DIY release.** ESP32-S3 SuperMini boards in printed probes, strip calibration, web page, documented build
- [ ] **v1.x: more checks.** Pluck comparison on more printers, noise and drift logs,
      probe heads for short spans and stacked belts
- [ ] **v2.0: product.** Custom PCB (ESP32-S3-WROOM-1 module, buck-boost from 2–3× AAA, USB-C),
      a standard purchasable load cell and a probe designed around it, enclosure, power switch, auto-off,
      radio certification
- [ ] later: show Hz-equivalent at a chosen span, logging on the phone page, built-in pluck (mic) mode
      to cross-check

## Contributing

Early days. Issues and discussion are welcome, especially belt-path
measurements from printers other than Vorons: free span length, clearance
around the belt, and how the belts are stacked.

## License

MIT for everything in this repo: firmware, tools, CAD models and exports, and
docs ([LICENSE](LICENSE)).
