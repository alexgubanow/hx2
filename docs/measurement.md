# Measurement method

## TL;DR

A **3-point deflection fixture**: two outer anvils `s` apart and a center plunger on a load cell
push the belt in by a fixed deflection `d`. Read the force and convert it to tension in newtons.
Hz is only a derived "equivalent" for people who think in Hz.

In probe v1 ([cad/](../cad/)) the anvils are bearing posts, the plunger is a nose sleeve on the
load cell, and `d` is fixed by the frame geometry, with nothing to adjust.

## Options considered

| Method | How | + | − | Verdict |
|---|---|---|---|---|
| **3-point, force at fixed deflection** | Fixture pushes belt a set `d` between anvils `s` apart, load cell reads `F` | Independent of printer span and belt mass. Static reading, quiet. Cheap parts. Two channels are easy | Fixture has to fit on the belt. Deflection adds a little tension. Belt bending stiffness gives a small offset | **Chosen** |
| 3-point, deflection at fixed force | Spring pushes with a set force, measure `d` (Gates "Krikit"-style) | Simple mechanics | Needs a displacement sensor. Low resolution. Hard to automate | No |
| Frequency / pluck (Hz) | Pluck the span, measure the fundamental (mic, accelerometer, phone app) | No contact. Community standard (Voron: 110 Hz @ 150 mm) | Depends on span length **and** belt linear mass. Needs a pluck. Noisy rooms. One belt at a time | Later as a **cross-check mode** |
| Inline load cell | Load cell in the tensioner/idler | True tension, continuous | Different for every printer, invasive | No (not portable) |
| Printer's own span as the 3 points | Push the belt mid-span relative to the frame | No fixture span needed | `s` becomes the printer's span. You need a reference to the frame. Idler compliance comes in | No |

## The math

### Force to tension (3-point)

Each half of the deflected belt makes an angle θ with the straight line. The
plunger supports the vertical components of both halves:

```
F = 2·T·sinθ,     sinθ = d / sqrt(d² + (s/2)²)

=>  T = F / (2·sinθ)                 exact for an ideal flexible string
    T ≈ F·s / (4·d)                  small angle (d << s), error < 0.3% at d/s = 1/30
```

`s` is the **fixture's** anvil spacing, not the printer's span. That is why
this method carries over between printers.

Worked numbers (from `tools/tension.py design`):

| T (N) | s (mm) | d (mm) | F on cell | F/T | extra path |
|---|---|---|---|---|---|
| 10 | 80 | 2.5 | 1.25 N (127 g) | 0.125 | 0.16 mm |
| 15 | 80 | 2.5 | 1.87 N (191 g) | 0.125 | 0.16 mm |
| 15 | 60 | 3.0 | 2.99 N (304 g) | 0.199 | 0.30 mm |
| 15 | 100 | 2.0 | 1.20 N (122 g) | 0.080 | 0.08 mm |
| 8.4 (6 mm GT2, Voron 110 Hz) | 80 | 2.5 | 1.05 N (107 g) | 0.125 | 0.16 mm |
| 12.5 (9 mm GT2, Voron 110 Hz) | 80 | 2.5 | 1.56 N (159 g) | 0.125 | 0.16 mm |

**Starting design point: s = 80 mm, d = 2.5 mm.** The load is about 0.125 × the
belt tension: 97–117 g for 6 mm GT2 and 145–174 g for 9 mm GT2 at the target
presets. A 300–500 g cell has plenty of overload margin for clumsy hands, and so does a
1 kg cell. The HX711 resolves well below 0.1 g, so resolution isn't the
limit. Fixture repeatability is.

### How errors in `s` and `d` show up

Small-angle form, with `F` measured:

```
dT/T ≈ ds/s − dd/d
```

- A **0.1 mm** error in `d` (2.5 mm) gives a **4 %** tension error. **`d` is the critical
  dimension.** Fix it mechanically (in probe v1, by the frame geometry, so print accuracy
  matters) and calibrate the rest out (the strip calibration below).
- A 0.5 mm error in `s` (80 mm) gives 0.6 %. Not critical.
- Load-cell beam compliance (a 1 kg bar cell deflects roughly 0.1–0.3 mm at full scale) eats into
  `d` in proportion to the force. That is linear, so end-to-end calibration absorbs it.

For **Δ between A and B**, any error that is the same in both probes cancels.
What matters is that the two probes **match**. See the swap test in
[risks.md](risks.md).

### How it scales with span length

- **3-point fixture:** it doesn't. `F` depends on `T`, `s` and `d`, and the fixture sets `s` and `d`.
  The printer's span only has to be **at least `s` + clearance** and straight.
- **Second-order effect: added tension.** Pushing the belt in lengthens its path by
  `ΔL = 2·sqrt(d² + (s/2)²) − s ≈ 2d²/s` (0.16 mm at the design point).
  That stretch spreads over the belt length between the idlers that hold it, `L_eff`,
  and raises tension by about `ΔT ≈ EA·ΔL / L_eff`. GT2 fiberglass belts are stiff, so
  on a **short printer span** ΔT can be several % of T. That makes the reading depend a
  little on the printer's span after all. Mitigations: keep `d²/s` small, and
  measure it (read at two different `d` values on the same belt: if T changes, the
  stretch is significant). EA for real belts is **unknown here, so measure it on
  a known-tension rig** if it matters (the strip calibration doesn't need it).
- **Hz method:** scales strongly with span (next section).

### Hz method and how to compare

An ideal string fixed at both ends:

```
f = (1 / 2L) · sqrt(T / μ)      =>     T = 4 · L² · f² · μ
```

`L` = free span (m), `μ` = linear mass (kg/m). Weigh 1 m of your actual belt.
Rough values are about 7.7 g/m (6 mm GT2) and about 11.5 g/m (9 mm GT2), but
brands vary.

| f | L | μ | T |
|---|---|---|---|
| 110 Hz | 150 mm | 7.7 g/m | 8.4 N (Voron guide value) |
| 120 Hz | 150 mm | 7.7 g/m | 10.0 N |
| 120 Hz | 150 mm | 11.5 g/m | 14.9 N |

Notes:

- `T ∝ L²·f²`. **A Hz number means nothing without the span it was measured on.**
  10 % error in `L` gives 21 % error in T.
- Hz also depends on `μ`, so 120 Hz on a 9 mm belt is ~50 % more tension than 120 Hz on 6 mm.

**How to compare HX2 with Hz in practice**

1. Pick one belt span. Measure its free length `L` and weigh 1 m of the same belt for `μ`.
2. Pluck and measure `f` with a phone spectrum app. Repeat 5×.
3. Measure the same span with HX2, giving `T_hx2`.
4. Compute `T_hz = 4·L²·f²·μ`. Do this at 3–4 tensions.
5. Plot `T_hx2` against `T_hz`. You expect a straight line. The slope is the
   systematic error of one method versus the other, and the intercept is mostly the
   belt's bending stiffness.

The firmware can later show an **"equivalent Hz at L mm"** using a stored `L`
and `μ`, so users can follow existing guides.

## Target tension

HX2 is for 3D printers, so its presets follow the printer community's rule, not the belt
maker's generic one.

**HX2 presets** (`target 6mm` / `target 9mm`, the buttons on the phone page,
[firmware/README.md](../firmware/README.md)):

| Belt | Rule | Tension | Load on the cell (s = 80, d = 2.5) |
|---|---|---|---|
| 6 mm GT2 | 110 Hz over 150 mm (band 105–115 Hz) | 8.4 N (7.6–9.2 N) | 107 g (97–117 g) |
| 9 mm GT2 | 110 Hz over 150 mm (band 105–115 Hz) | 12.5 N (11.4–13.7 N) | 159 g (145–174 g) |

- **Source:** the Voron build guides tension the A/B belts by plucking a 150 mm span to about
  110 Hz. Tension from frequency is `T = 4·L²·f²·μ`, with μ = 7.7 g/m (6 mm) and 11.5 g/m (9 mm);
  weigh 1 m of your belt if it's another brand, μ varies. Voron's A/B belts (V2.4, Trident) are
  9 mm, so the 6 mm preset is the same rule applied to a 6 mm belt.
- **Why so low:** the belt only accelerates a light toolhead (0.5 kg at 20 m/s² is ~10 N in
  total), so tension only has to keep the slack side from going slack. Glass-fibre GT2 belts get
  their stiffness from the cords, not from pre-tension, so more tension barely improves
  positioning. It does load the motor shafts, the small idler bearings and printed parts, which
  creep. The 110 Hz value is where print quality stopped improving in practice.
- **Measured:** a Trident AWD tuned by pluck read 15–16 N on HX2 (both belts within 1 N), a little
  above the 9 mm band. That was before the strip calibration; the calibrated check is on the K1C below. For a CoreXY, getting A and B equal matters more than the exact value.

**Gates, for comparison** ([Light Power & Precision Drive Design Manual](https://www.gates.com/content/dam/documents-library/catalogs/light-power-and-precision-manual.pdf),
section III "Belt Tensioning", pp. 64–66; belt section "2MGT GT3", the same 2 mm GT tooth profile
printers use as "GT2"). All values per span:

| | 6 mm | 9 mm | Meaning |
|---|---|---|---|
| Minimum Tst (Table 7) | 2.1 lb = 9.3 N | 3.2 lb = 14.2 N | least tension for the belt to wrap and mesh; for lightly loaded motion-transfer drives |
| General static tension (Table 8) | 10 lb = 44.5 N | 17 lb = 75.6 N | "a quick value ... as a starting point" for power-transmission drives with loosely known loads |

- Table 8 is for drives that carry real torque against loads known only roughly, on metal
  pulleys and shafts. For registration (positioning) drives Gates says to start from Table 8
  × 1.5–2.0 and then "determine experimentally". The Voron value is that experiment, for light
  printers.
- The Voron targets sit around Gates' **minimum** (Table 7), a quarter of Table 8 or less.
- Gates' tension after installing: new belts 1.0–1.1 × Tst, used belts 0.7–0.8 × Tst.

Set your own with `target <min> <max>` (N) or Custom on the page if your printer tests better
elsewhere.

## Calibration (per probe, stored on its board)

Every printed probe is a little different (cell, frame, nose), so each probe is calibrated as a
whole assembly with a **printed reference strip**. No weights, no rig, no spare belt.

### Reference strips

A strip 120 mm long, laid across the probe, is bent in three points like a belt: the two bearing
posts hold it and the nose pushes its middle. Its force on the nose follows from beam theory:

```
F = 4 · E · w · t³ · (d + t − t_belt) / s³
```

- `E`: bending modulus of the printed plastic, from the maker's datasheet (printed test bars, 100 % infill)
- `w`, `t`: the strip's width and thickness, **measured** at its centre (t counts cubed: 1 % in t is 3 % in F)
- `s = 80`, `d = 2.5`: probe span and nose deflection for a belt of thickness `t_belt = 1.4`.
  The bearings and the nose touch opposite faces, so a thicker strip is bent further
- The spreadsheet shows F as the belt tension that gives the same nose force (F / 0.1248)

Print them with [tools/strips_gcode.py](../tools/strips_gcode.py), which reads your OrcaSlicer
printer, filament and process profiles and writes one strip per belt width (6 and 9 mm), 100 %
solid with every line along the strip, labelled as Klipper objects:

```
python tools/strips_gcode.py --printer "<printer profile>" --filament "<filament profile>" \
    --process "<process profile>" --material PLA -o strips-pla.gcode
```

Use **PLA** (Bambu PLA Basic publishes a bending modulus: 2750 ± 160 MPa) as the reference. PETG
strips come off the bed bowed and read ±1 N depending on which side is up; they're usable only
averaged over both sides. Let fresh strips rest a day, and store them flat.

### Calibrating a probe

1. Tare with nothing on the probe.
2. Lay the calibration strip (`pla_9mm`) across the probe, centred on the nose crown, and wait for
   a steady reading.
3. On the phone page, Setup: enter the strip's value in **Rig correction** and press **Apply**.
   This sets `k = T_known / T_read`, replacing any earlier correction.
4. Flip the strip: the reading should stay within about 0.1 N. Then **Save to board**.

The strip's value comes from [hx2-strip-calibration.xlsx](hx2-strip-calibration.xlsx): enter
your strips' measured sizes and both-side readings, mark the strips whose E comes from a datasheet
as anchors, and the sheet gives the value to apply (B10) and what every other strip should read
after calibration (column R). The author's set calibrates `pla_9mm` at **9.4 N** (mean of the PLA
and PETG anchors); PLA alone would give 8.68 N.

The force calibration (Calibrate with grams on the page) is optional: the rig correction covers
the cell too. It's still useful for checking a cell with known masses.

### Results (probe v1, December 2026)

- Same strip, flipped and re-placed: within **0.1 N** (PLA, ASA) once the nose has its crown.
- 6 mm and 9 mm strips of one spool agree within ±5 % after the thickness correction.
- Cross-check by pluck on a Creality K1C, 200 mm free span, 6 mm belt (7.7 g/m): the probe read
  **9.9 N**, the pluck gave 90.8 Hz = **10.16 N**. Agreement 2.6 %, inside the uncertainty of
  belt mass and span length.

Expected uncertainty: A vs B **1–2 %** (both probes calibrated on the same strip), absolute
**±5–8 %** (datasheet modulus). Aim for the middle of the target range.

## Measurement protocol

- Tare before each printer. Centre the belt on the nose crown, probe square to the belt.
- Take 2–3 readings and use the middle one.
- Check both probes on the reference strip now and then; recalibrate if one is more than 0.2 N off.
- Use the same toolhead position every time. Center it so the spans are comparable.
- Keep motors **consistently** unpowered (or powered). On AWD, unpowered is easier to repeat.
- Measure **corresponding spans** of A and B (same side, same section of the run).
  Tension isn't uniform around a loop (idler friction), so Δ is only meaningful
  between equivalent spans.
- Read at a fixed time after placing the probe (firmware "stable" flag) so creep doesn't
  depend on the operator.
