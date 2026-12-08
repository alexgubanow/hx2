# app/

The HX2 phone page: one HTML file, no build and no dependencies. It talks to the boards over Web
Bluetooth: both belts live, tare, hold, target range, and per-board setup (belt letter,
calibration, save).

## Open it

Web Bluetooth only runs on pages served over **HTTPS** (or from `localhost`).

- **Published:** **https://alexgubanow.github.io/hx2/**. GitHub Pages serves this folder; the
  workflow [.github/workflows/pages.yml](../.github/workflows/pages.yml) redeploys it whenever `app/`
  changes on `main`. On a phone, add it to the home screen to open it like an app.
- **Local copy, for testing changes:** from the repo root run `python -m http.server 8000`, then open
  `http://localhost:8000/app/` in Chrome or Edge.

| Platform | Browser |
|---|---|
| Android | Chrome, Edge (allow "Nearby devices" when asked) |
| Windows, macOS, Linux, ChromeOS | Chrome, Edge |
| iPhone, iPad | **Bluefy** (free). Safari, and Chrome on iOS (Apple's engine), have no Web Bluetooth |
| any | Firefox: no Web Bluetooth |

## Use

1. **Connect**, then pick `HX2 A` or `HX2 B`. Either one: the page shows both belts, and the board
   passes every command on to the other. The header shows which board you're connected to.
2. With the probes off the belts: **Tare**. It zeroes both boards; they also zero themselves at power-up.
3. Pick the **target**: 6 mm or 9 mm GT2, or Custom (min–max in N). It's saved on both boards.
4. Slide the probes onto the belts and tension until both rows are framed in green. The middle line is
   the middle of the target range; within ±20 % of it the bar grows out of the middle line instead of
   filling from the left, as on the OLED. Below the bars: **A − B**.
5. **Hold** freezes both values, on the page and the OLEDs, so you can read them after taking the
   probes off.

**Units:** N or lbf, on the page only.

**Setup** applies to the board you're connected to:

- **Belt measured by this board's probe:** A or B. Set once per board, then Save to board.
- **Rig correction:** the calibration. Put the reference strip on the probe, enter its value, Apply,
  then Save to board ([how](../docs/measurement.md#calibration-per-probe-stored-on-its-board)).
- **Show grams:** this board's row shows the force on the nose in grams, to check the load cell with a
  known mass (a 2 € coin is 8.5 g). The other belt stays in N. Not saved.
- **Force calibration (Calibrate, Reset):** calibrates the load cell alone with a known mass. Optional:
  the rig correction covers the whole probe. Reset puts scale, rig correction and geometry back to
  defaults and saves at once.
- **Probe geometry:** `s` and `d`. Leave them at 80 and 2.5 for probe v1.
- **Save to board** stores the belt letter and the calibration; without it they're lost at power-off.
  The text at the bottom is the board's status.

## Protocol

GATT service `6e0f4c10-8c3a-4b8e-9d4e-48583200a010`, documented at the top of
[firmware/components/radio/app_service.c](../firmware/components/radio/app_service.c). The target
presets and the ±20 % fine band are copied from `firmware/main/config.hpp`: change both together.
