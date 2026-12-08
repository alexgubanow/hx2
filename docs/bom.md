# BOM

Prices are rough single-unit guides (AliExpress / local electronics shops, 2026).
Verify locally.

## PoC build (chosen, bought locally in LT)

| Qty | Part | Source | Price | Notes |
|---|---|---|---|---|
| 2 | ESP32-S3 dev board | own stock | — | use the native **USB** port for flashing and the serial console |
| 2 (+1 spare) | HX711 module, ~20×16 mm, pins VCC/GND/DT/SCK | [rcl.lt ABA04](https://rcl.lt/products/aba04-svorio-jutiklio-modulis-hx711) | 2.20 € ea (1.96 € @4+) | **module only, no load cell** |
| 2 | Load cell, **salvaged from digital spoon scales** | own stock | — | capacity and output unknown, see checks below |
| 2 | 0.91" 128×32 OLED, SSD1306, 4-pin I²C | own stock | — | |
| 1 | breadboard, jumpers, 2×20 headers | own stock | — | |

**Check on each spoon-scale cell before building around it:**
- **Full bridge (4 wires) or half bridge (3 wires)?** The HX711 needs a full bridge. A 3-wire half
  bridge can be completed with two matched resistors (e.g. 1 kΩ 0.1 %), but drift gets worse.
- **Bridge resistance:** measure E+ to E− and A+ to A−, typically ~1 kΩ. This also identifies the wires.
- **Capacity:** spoon scales are usually 300–500 g. At the design point (s = 80, d = 2.5) the cell
  sees 0.125 × the belt tension: **97–117 g for 6 mm GT2** (7.6–9.2 N) and **145–174 g for 9 mm GT2**
  (11.4–13.7 N) at the Voron targets, and ~200 g for a 15–16 N belt. A 300–500 g cell covers that with
  margin; add a **mechanical overload stop** on the beam for clumsy hands. The 1 kg bar cell (item 2)
  works too, at under 20 % of its range. Read the label on the cell or the scale's max rating.
- **Mounting:** sketch the hole positions and threads. The probe head gets designed around them.

**Check on each HX711 when it arrives:**
- **RATE**: the listing says "10 Hz or 80 Hz", depending on the RATE pin (chip pin 15). Confirm with a multimeter that it goes to GND, which is 10 SPS. If it reads 80 SPS, the noise will be much worse.
- **E− to GND continuity.** Some cheap clones leave E− floating. If they aren't connected, bridge them.

## Electronics (generic)

| # | Qty | Part | Example / spec | ~Cost | Notes |
|---|---|---|---|---|---|
| 1 | 2 | MCU | ESP32-S3 dev board (DevKitC-1, S3-Zero or S3 Super Mini), one per probe | $3–6 ea | see [mcu.md](mcu.md) |
| 2 | 2 | Load cell | 1 kg aluminium bar cell, ~80×12.7×12.7 mm, 4-wire | $1–3 ea | often sold as a kit with an HX711 |
| 3 | 2 | ADC | HX711 module (green or purple) | $0.5–1.5 ea | check the RATE pin is at 10 SPS |
| 4 | 2 | Display | OLED, **white or green**: 0.91" SSD1306 128×32 I²C | $1–3 | one per board; the only display the firmware supports |
| 5 | 2 | Probe connector | GX12 4-pin aviation pair **or** JST-XH 4-pin | $0.5–1.5 | makes probes replaceable |
| 6 | — | Wire | 4-core shielded or twisted cable, 0.5–1 m per probe | $1 | shield to GND at the HX711 end |
| 7 | — | Misc | perfboard, headers, heat-shrink | $1 | |

**Electronics total: about $15–28** (two boards, each with its own display). No buttons: tare, hold and
setup are on the phone page ([app/](../app/)).

### Later (v1 handheld; goes on the custom PCB)

| Part | Example | ~Cost |
|---|---|---|
| MCU module | ESP32-S3-WROOM-1-N8 | $3–4 |
| 2× or 3× AAA holder | PCB-mount or wired | $0.5–1 |
| Buck-boost to 3.3 V | TI TPS63802 + its inductor (see [power.md](power.md)) | $1.5–2.5 |
| Power path | Schottky (USB) + P-MOSFET (battery), 100 k | $0.3 |
| USB-C | 16-pin receptacle, 2× 5.1 k CC, USBLC6-2 ESD | $0.5 |
| Slide switch | SS12D00 | $0.1 |
| Battery divider | 2× 1 M + 100 nF to GPIO1 | — |

## Probe v1 (per probe, see [cad/](../cad/))

| Qty | Part | Notes |
|---|---|---|
| 1 | Printed frame | `hx2-probe-v1-frame.stl`. **PETG/ASA/ABS, not PLA** (PLA creeps under steady load) |
| 1 | Printed nose sleeve | `hx2-probe-v1-nose.stl`, same material |
| 2 | Printed lids | `hx2-probe-v1-lid-l.stl`, `hx2-probe-v1-lid-r.stl`, same material |
| 2 | Printed OLED spacers | `hx2-probe-v1-oled-spacer.stl` |
| — | Fit-test coupon (optional) | `hx2-probe-v1-coupon-posts.stl`, about 2 g. Print it first to check the posts, rib and inserts against your cell |
| 6 | 625ZZ bearing (5×16×5) | 3 per post. Common size in EU shops; bridges several GT2 teeth |
| 2 | Axle tube, 15 mm long, OD 4.9–5.0 / ID 3.2 | Brass/steel tube (best) or print `hx2-probe-v1-spacer.stl` |
| 2 | M3×25 countersunk (DIN 7991) | Bearing axles. Self-tap into the frame |
| 2 | M3×6 countersunk (DIN 7991) | Nose sleeve into the cell's thin-end threads |
| 2 | M3 heat-set insert, M3×4 (Ø4 hole, 4.6 mm deep) | Roof, holds the cell |
| 2 | M3×20 button head (ISO 7380) | Cell thick end into the inserts, from below through the cell plug (heads sit in the plug's Ø6.2 × 1.9 counterbores; the cell sits flat on the roof seat) |
| 3 | M3×8 button head (ISO 7380) | Lids: both outer-front end-wall pilots and the ESP32 bay post. Thread into the Ø2.5 pilots |
| 1 | M3×12 button head (ISO 7380) | Left lid through the lid stem and the HX711's back hole into its post (clamps the board) |
| 1 | Load cell | Spoon-scale cell (PoC), flipped, thin-end step towards the belt |
| 1 | HX711 module | Inside the probe head |
| 2 | 1 kΩ resistor, matched (0.1 % / 25 ppm or same reel) | **Only for a 3-wire half-bridge cell**, completes the bridge (see [hardware/README.md](../hardware/README.md)) |

## Calibration kit

| Item | Why |
|---|---|
| Reference strips | Printed PLA strips, 120 mm, from [tools/strips_gcode.py](../tools/strips_gcode.py). Calibrates the whole probe, see [measurement.md](measurement.md#calibration-per-probe-stored-on-its-board) |
| Calipers | 0.01 mm, to measure each strip's thickness and width |
| Known masses (optional) | US nickel 5.000 g, or water weighed on a kitchen scale, to check a load cell |

## About "spoon scale" donors

Cheap spoon/kitchen scales are tempting but often **not** a shortcut:

- Most use a **chip-on-board ADC** (a black blob under epoxy) driving the LCD directly.
  There's often **no HX711 to reuse**, and the blob can't be read from outside.
- Their load cells are usually small, odd-shaped beams (300–500 g range) with no
  mounting holes you can design around, and they differ between batches. That makes a
  replaceable probe design hard to repeat.
- A new **1 kg bar cell plus HX711 kit costs about the same as a spoon scale** ($2–4).

They're still fine as a source of cells for experiments. For a design other
people can rebuild, **specify the standard bar cell + HX711 kit**.
