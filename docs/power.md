# Power

**Decision:** 2 or 3 **AAA** cells, through one **buck-boost** regulator to 3.3 V. USB-C powers the board
too (flashing, console, bench use), and the batteries are never charged on the board.

The board takes either cell count: the regulator covers both, so 2 vs 3 AAA is a choice of holder and
enclosure, not a different circuit.

## Why buck-boost

| Source | Voltage | vs 3.3 V |
|---|---|---|
| 2× AAA alkaline, fresh → empty | 3.2 → 1.8 V | always below: needs boost |
| 3× AAA alkaline, fresh → empty | 4.8 → 2.7 V | starts above, ends below: needs buck **and** boost |
| 2× / 3× AAA NiMH | 2.6 → 2.0 V / 3.9 → 3.0 V | below, or crosses 3.3 V |
| USB VBUS | 5 V | above |

An LDO would drop out on 3 cells at about 1.15 V per cell, leaving much of the capacity unused, and
can't run from 2 cells at all. A boost-only regulator handles 2 cells but not USB or a fresh 3-cell pack.
One buck-boost covers every row above.

**Candidates** (check the current datasheet before layout):

| Part | Input | Notes |
|---|---|---|
| **TI TPS63802** | 1.3–5.5 V (≥ 1.8 V to start) | 2 A, low quiescent current, small QFN. Adjustable output, set 3.3 V with a divider |
| TI TPS63020 | 1.8–5.5 V | older, bigger QFN, more layout examples around |

Copy the datasheet's reference layout exactly, inductor part number included. Both are QFN parts with a
thermal pad: stencil and hot air, same as the module's ground pad.

## Circuit

```
USB VBUS ──►|── Schottky ───────────────┐
                                         ├── VSYS ──► buck-boost ──► 3V3 ──► module, OLED,
BAT+ ── switch ── P-MOSFET (ideal diode) ┘                                 ferrite ─► probes A/B
                    gate ── VBUS, 100 k to GND
BAT+ ── 1 M ──┬── 1 M ── GND        (battery sense, after the switch)
              └── GPIO1 (ADC1), 100 nF to GND
```

- **Power path:** without USB the MOSFET's gate is pulled low and the battery feeds VSYS. With USB in,
  the gate goes to 5 V, the MOSFET turns off and the battery isn't loaded or back-fed. The MOSFET is
  oriented so its body diode also blocks a reversed battery.
- **Power switch:** a slide switch in the battery line for v1. Later the firmware can use deep sleep and
  wake on the button (GPIO2 is an RTC pin), which makes the switch optional.
- **Battery sense:** 1 M / 1 M halves 4.8 V to 2.4 V, inside the ADC range. The 100 nF gives the ADC a low-impedance
  source. Draw: about 2.4 µA at 4.8 V.
- **Probes:** each probe connector gets a ferrite bead and 10 µF + 100 nF, so switching ripple stays out of the
  HX711 excitation (see [risks.md](risks.md), supply noise).

## Battery life (estimate, not measured)

| Load at 3.3 V, per board | Current |
|---|---|
| ESP32-S3 at 80 MHz, radios off | ~20–30 mA |
| HX711 | ~1.5 mA |
| Load cell bridge (1 kΩ spoon-scale cell) | ~3.3 mA (a 350 Ω cell draws ~9.4 mA) |
| OLED, mostly black screen | ~5–20 mA |
| **Total, radio off** | **~30–55 mA → ~0.1–0.18 W** |
| BLE link to the other board (connected, 50–100 ms interval) | a few mA more (to measure) |

AAA alkaline holds roughly 1.2 Wh per cell at this drain. With ~85 % converter efficiency:

- **2× AAA:** ~2.4 Wh → roughly **11–20 h** of measuring.
- **3× AAA:** ~3.6 Wh → roughly **17–30 h**, and it stays above the regulator's start-up voltage longer.

A tension check takes minutes, so either is enough with **auto-off**. Without it, a forgotten
tool drains its cells in a day. Measure the real current on the PoC before choosing.

**Two-board link:** BLE, not Wi-Fi/ESP-NOW. ESP-NOW needs the Wi-Fi receiver on all the time
(~80–100 mA, a third of the battery life). A BLE connection wakes the radio for about a millisecond
per connection event, so its cost is small next to the CPU and the OLED. Two caveats:

- The prebuilt Arduino core ships with BLE modem sleep and automatic light sleep off
  (`CONFIG_BT_CTRL_MODEM_SLEEP`, `CONFIG_PM_ENABLE`), so the controller's clocks stay on between
  events. Turning them on needs a custom core build (e.g. pioarduino with `custom_sdkconfig`).
- Until the boards are linked, each advertises every 100 ms and scans 37 ms of every 307 ms.

**Recommendation:** 3× AAA if the enclosure allows it, 2× AAA for the smallest handheld.

## Firmware to-dos for battery use

- Auto-off after a few idle minutes: HX711 power-down (also cuts the bridge excitation), OLED power save,
  then deep sleep with wake on the button.
- Read the battery on GPIO1 and show a low-battery mark. Cut-off around 0.9 V per cell (alkaline).
