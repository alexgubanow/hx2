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

1. **Connect**, then pick `HX2 A` or `HX2 B` (either one: the page shows both belts and the board
   passes commands on to the other). The header shows which board it is and its BLE address.
2. Probes unloaded: **Tare** (both boards; they also zero themselves at power-up).
3. Pick the **target** (6 mm / 9 mm GT2, or min/max), slide the probes onto the belts, and tension until both
   rows are framed in green. The middle line is the middle of the target range; within ±20 % of it
   the bar grows out of the middle line instead of filling from the left, as on the OLED.
4. **Hold** freezes both values (screen and page), to read after taking the probes off.

**Setup** (per board, the one connected): which belt its probe measures, **calibration mode**
(the board's own row, on the page and its screen, shows the force on the probe's nose in grams:
put known masses on it to check the calibration), force calibration with a known mass, rig
correction (the reference-strip calibration, [docs/measurement.md](../docs/measurement.md#calibration-per-probe-stored-on-its-board)), fixture geometry, and **Save**. The status text at the bottom is the
board's `show` output.

## Protocol

GATT service `6e0f4c10-8c3a-4b8e-9d4e-48583200a010`, documented at the top of
[firmware/components/radio/app_service.c](../firmware/components/radio/app_service.c). The target
presets and the ±20 % fine band are copied from `firmware/main/config.hpp`: change both together.
