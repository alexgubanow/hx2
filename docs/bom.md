# BOM

Parts for **one HX2: two probes**, one per belt. Prices are rough single-unit prices in the EU
(2026), to give an idea of the total.

**Total: about 35–55 € for the pair**, plus filament.

## Electronics (per pair)

| Qty | Part | Notes | ~Price |
|---|---|---|---|
| 2 | ESP32-S3 SuperMini | The probe's right bay is made for this board. Other ESP32-S3 boards run the firmware but don't fit | 4–6 € ea |
| 2 | HX711 module, 33.5 × 20.5 mm, pins VCC/GND/DT/SCK | The usual green module. Check the two points below | 1–2 € ea |
| 2 | Load cell from a digital spoon scale, 45 × 9 × 5.5 mm | The probe is modelled around this cell. Check it against the list below | 5–8 € ea (the scale) |
| 2 | 0.91" OLED, 128 × 32, SSD1306, 4-pin I²C | Any colour | 2–3 € ea |
| — | Thin hook-up wire, heat-shrink | All wiring is inside the probe, a few cm per connection | 1 € |
| 2 | USB-C cable and a phone charger or power bank | Powers each probe | — |
| 4 | 1 kΩ resistor, matched (0.1 % / 25 ppm, or neighbours from one reel) | **Only for 3-wire half-bridge cells**, two per cell, see [hardware/README.md](../hardware/README.md) | — |

**Load cell, before you build around it:**
- **Size and mounting:** compare it with `load_cell` in the model ([cad/](../cad/)): 45 × 9 × 5.5 mm,
  two M3 threads in the thin end, two Ø5.35 counterbores in the thick end. A cell that differs needs the
  probe's cell parameters changed.
- **Full bridge (4 wires) or half bridge (3 wires)?** A half bridge works with two matched resistors
  added, at half the signal and with more drift.
- **Bridge resistance:** E+ to E− and A+ to A−, usually about 1 kΩ. This also tells you which wire is which.
- **Capacity:** spoon scales are usually 300–500 g. The cell sees 0.125 × the belt tension: 97–117 g for
  6 mm GT2 and 145–174 g for 9 mm GT2 at the target presets, about 200 g for a 16 N belt.

**HX711 module:**
- **RATE pin:** must be at GND for 10 samples per second. Some modules come set to 80 SPS, which is
  much noisier. Check with a multimeter (chip pin 15 to GND).
- **E− to GND:** some clones leave E− floating. If there's no continuity, bridge them.

## Printed parts (per probe)

PETG, ASA or ABS. Not PLA: it creeps under steady load. Files in [cad/export/](../cad/export/), print
settings in [cad/README.md](../cad/README.md#print).

| Qty | Part | File |
|---|---|---|
| 1 | Frame | `hx2-probe-v1-frame.stl` |
| 1 | Nose sleeve | `hx2-probe-v1-nose.stl` |
| 1 | Cell plug | `hx2-probe-v1-cell-plug.stl` |
| 2 | Lids, left and right | `hx2-probe-v1-lid-l.stl`, `hx2-probe-v1-lid-r.stl` |
| 2 | OLED spacers, left and right | `hx2-probe-v1-oled-spacer-l.stl`, `hx2-probe-v1-oled-spacer-r.stl` |
| 2 | Axle tubes, 15 mm (or use metal tube, below) | `hx2-probe-v1-spacer.stl` |

About 50 g of filament per probe.

## Hardware (per probe)

| Qty | Part | Where | ~Price |
|---|---|---|---|
| 6 | 625ZZ bearing (5 × 16 × 5) | 3 per post | 0.5–1 € ea |
| 2 | Axle tube, 15 mm long, OD 4.9–5.0, ID 3.2 (brass or steel; or print it) | inside each bearing stack | — |
| 2 | M3 heat-set insert, M3 × 4 | roof, hold the cell | 0.1 € ea |
| 2 | M3 × 25 countersunk (DIN 7991) | bearing axles, self-tap into the frame | |
| 2 | M3 × 6 countersunk (DIN 7991) | nose sleeve into the cell's thin-end threads | |
| 2 | M3 × 20 button head (ISO 7380) | cell and cell plug, from below into the inserts | |
| 3 | M3 × 8 button head (ISO 7380) | lids: one in each outer front corner, one on the ESP32 bay post | |
| 1 | M3 × 12 button head (ISO 7380) | left lid, through the HX711's back hole | |

Screws and inserts: about 2–3 € per probe.

## Calibration

| Item | Why |
|---|---|
| Reference strips | Printed PLA strips, from [tools/strips_gcode.py](../tools/strips_gcode.py). Calibrate the whole probe, see [measurement.md](measurement.md#calibration-per-probe-stored-on-its-board) |
| Calipers, 0.01 mm | Measure each strip's thickness and width |
| Known mass (optional) | To check a load cell, not needed for calibration. 2 € coins are 8.5 g each: a stack of 12 is 102 g |
