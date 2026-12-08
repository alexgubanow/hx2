# Assumptions & design risks

Ranked roughly by how likely each is to hurt the project. Each risk has a cheap
test to run **before** committing to a design.

## 1. Fixture repeatability (highest risk)

The reading is only as good as how repeatably the probe sits on the belt: position, tilt, the
belt not square to the posts, and a hand pressing on the probe all change `F`.

- `d` is the critical dimension: 0.1 mm off gives 4 % off (see [measurement.md](measurement.md)).
  In probe v1 it is fixed by the frame, so it depends on print tolerances and on how well the
  belt seats against the posts and the nose.
- Holding force must go into the frame, never through the load cell.
- **Test:** place, read, remove, repeat 10× on the same span. Target spread < 2 %.
  Try different people and slightly different positions. On the reference strips, v1 repeats within
  0.1 N (re-placed or flipped); the same test on a printer belt is still to do.

## 2. Belt-path geometry differs between printers

- Printers need a **free straight span ≥ s + margin** (~100 mm for s = 80). Short spans
  (some Bambu-style and enclosed designs) may need an s ≈ 50–60 mm head.
- **Clearance:** the anvils go on one face of the belt and the plunger on the other. Many printers
  have only a few mm between the belt and an extrusion or panel.
- **Stacked belts** (Voron-style A over B): the gap between the two belts limits how thick the
  probe's far side can be. It's also a chance for a double-decker head that reads A and B at the same spot.
- **6 mm vs 9 mm:** the probe must take 9 mm and still center a 6 mm belt.
- **Test (cheap and needed now):** collect free span, clearance on both faces, belt width
  and stack gap from 4–5 printer models (start with the Trident AWD). Probe v1 assumes a free
  span ≥ 100 mm, about 8.1 mm on the far side of the belt and 24 mm on our side
  ([cad/README.md](../cad/README.md)). Check these before printing a set of probes.

## 3. Tension isn't one number per belt

Idler friction and toolhead position mean different spans of the **same** belt
can read differently. On AWD, the four motors (detent torque, powered or not)
add to that. Δ is only meaningful between **corresponding** spans measured
under the same conditions.

- **Test:** measure all accessible spans of belt A at three toolhead positions. If the spread is
  bigger than the A/B difference you care about, the protocol has to fix the
  position and spans.

## 4. Channel mismatch (bias in Δ)

Δ is the main output, so a constant offset between probe A and probe B is
worse than an absolute error shared by both.

- **Test: swap test.** Measure, swap the probes between belts, measure again. Δ should
  flip sign with the same magnitude. Half the difference is the channel bias.
  The firmware could store a per-channel trim from this.

## 5. Creep (load cell, plastic, belt)

- **Load cell:** cheap cells creep about 0.05–0.1 % of full scale over minutes. At 200 g on a 1 kg cell
  that's up to ~0.5 % of the reading. Minor.
- **Printed fixture:** PLA creeps noticeably under constant load. Use PETG/ASA, and keep plastic
  out of the load path where possible.
- **Belt:** relaxes a little right after deflection.
- **Mitigation:** read at a **fixed time** after the reading settles (firmware stable flag),
  not "whenever you look". **Test:** log 60 s after placing the probe (`stream` command) and see how far it drifts.

## 6. Belt isn't an ideal string

- **Bending stiffness** adds force that doesn't come from tension, so there's an offset at low T.
  It's larger for short `s` and wide belts.
- **Added tension from deflection** (`ΔL ≈ 2d²/s`) depends on the printer's span, so it's
  a small span dependence after all.
- **Tooth side vs smooth side:** an anvil touching the teeth gives a reading that varies with
  tooth phase unless it bridges several teeth.
- **Mitigation:** end-to-end calibration of each probe with a printed reference strip, small `d²/s`, and
  bearings wide enough to bridge several teeth (probe v1).
- **Test (done, v1.0):** strip calibration against the pluck method on a K1C, 200 mm span: 2.6 % apart.

## 7. HX711 noise and drift

Resolution isn't the problem (noise < 0.1 g against a ~150 g signal). The
risks are elsewhere:

- **Temperature drift** of zero. Tare right before measuring. Let things warm up ~1 min.
- **Supply noise** from OLED refresh or the dev board's regulator coupling
  into the excitation voltage. Add bulk + 100 nF caps at each HX711. On the custom PCB the
  buck-boost ripple is the main source: filter each probe feed (ferrite + 10 µF + 100 nF), see
  [power.md](power.md).
- **Long probe cables.** v1 has none: the HX711 and the ESP32-S3 sit in the probe, a few cm from the cell.
  If a later design moves the board out, keep the HX711 in the probe so only digital lines run down the cable.
- Clone HX711 boards vary (wrong RATE strapping, missing caps). Check each one.
- **Test:** both cells unloaded for 10 min. Log noise (p-p over 1 s) and drift.

## 7b. Salvaged spoon-scale load cells (v1)

The v1 probes use cells salvaged from spoon scales. They are an unknown quantity:
capacity, creep, temperature drift and how closely the two cells match are
all unspecified, and replacements won't be identical.

- Fine for proving the method, but each probe must be calibrated on its own (reference strip, see [measurement.md](measurement.md#calibration-per-probe-stored-on-its-board)).
- Small cells mean a small overload margin. Every probe head needs a hard stop that protects the beam.
- **Test:** the 10 min noise/drift log from §7 plus a 60 s creep log under a constant ~200 g, for each cell.
  If one cell is clearly worse, that sets the Δ resolution.
- For a design other people can rebuild, standardize on one documented cell later ([bom.md](bom.md)).

## 8. Calibration & storage

- Calibration with a weight (counts → N) is easy to get wrong: wrong orientation, or a
  cable tugging on the probe. Do tare and calibration in the same pose.
- Flash wear isn't a concern (calibration saves are rare).
- Storage has to survive firmware updates. The firmware keeps one versioned record in NVS
  (`firmware/components/settings`); an unknown version is ignored, not misread.

## 9. Things this design assumes and you should confirm

- [x] Target tensions follow the Voron rule (110 Hz over 150 mm): 7.6–9.2 N for 6 mm GT2 and
      11.4–13.7 N for 9 mm GT2, so the cell sees under ~200 g at s=80/d=2.5. A Trident AWD tuned by pluck
      read 15–16 N, before the strip calibration; to be redone (v1.x)
- [ ] Users accept a slide-on probe (vs a contactless pluck)
- [ ] Stock Trident A/B belts are 9 mm. Confirm on the Siboor AWD kit
