# Accuracy and limitations

What affects a reading, how to keep readings repeatable, and what HX2 v1 doesn't do yet. The math
behind it is in [measurement.md](measurement.md).

## 1. How the probe sits on the belt

The reading depends on the probe sitting the same way every time.

- **`d` is the critical dimension:** 0.1 mm off gives about 4 % off. The frame fixes it, so the belt must
  sit fully against both bearing stacks and the nose.
- Hold the probe by the frame and don't press it onto the belt: any extra force reads as tension.
- Keep the probe square to the belt, with the belt centred on the nose crown.
- On the reference strips, v1 repeats within 0.1 N when re-placed or flipped. To check yourself on a belt:
  place, read, remove, ten times on the same span; the spread should stay under 2 %.

## 2. Will it fit your printer

Probe v1 needs:

- a **free straight span of at least 100 mm** (the bearings are 80 mm apart),
- about **8.1 mm** of room on the far side of the belt (nose side),
- about **24 mm** on the bearing side.

Measure your belt path before printing. Stacked belts (A over B, as on Vorons) limit the far side to the
gap between the belts. 6 mm and 9 mm belts both fit. Printers with short spans need a probe with a
smaller `s` (50–60 mm), which v1 doesn't have yet.

## 3. Tension varies along a belt

Idler friction and the toolhead position make different spans of the **same** belt read differently.
On AWD printers the four motors add to that. Compare A and B only between **corresponding** spans:

- same side and same section of the run for both belts,
- the same toolhead position every time (centred is easiest),
- motors consistently off (or on).

## 4. Probe A vs probe B

Δ is what matters, so a constant offset between the two probes is worse than an error both share.
Calibrating both on the same reference strip keeps them within 1–2 %. To check: measure, swap the probes
between the belts, measure again. Δ should flip sign with the same size; half the difference is the
offset between the probes.

## 5. Creep

- Print the probe in PETG, ASA or ABS: PLA creeps under steady load.
- Cheap load cells and the belt itself relax a little over the first seconds. Read once the value is
  steady, after about the same time on each belt.

## 6. A belt isn't an ideal string

- Its bending stiffness adds a little force that isn't tension.
- Pushing it in by `d` stretches it slightly, which adds a little tension, more on short printer spans.
- The bearing stacks bridge several teeth, so the tooth position doesn't change the reading.

The strip calibration absorbs most of this. Checked against the pluck method on a printer: 2.6 % apart
([measurement.md](measurement.md#results-probe-v1-december-2026)).

## 7. Noise and drift

- **Zero drifts with temperature.** Let the probes run for about a minute, and tare right before measuring.
- **HX711 at 80 SPS** is much noisier: check the RATE pin ([bom.md](bom.md)).
- Noise and drift over long runs haven't been measured yet. `stream` in the serial console logs raw
  readings if you want to check your probes.

## 8. Spoon-scale load cells

Their capacity, creep and drift are unspecified, and two cells never match exactly. That's why each probe
is calibrated on its own. The probe has **no overload stop** yet: don't push the nose by hand or drop
the probe on it.

## 9. Calibration storage

Each board keeps its belt letter, calibration and target in flash. Firmware updates keep them: newer
firmware reads the records older versions wrote.
