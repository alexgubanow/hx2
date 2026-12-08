# Power

This is the plan for the v2 custom PCB. The v1 probes run from USB-C (a phone charger or power bank).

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
- **Power switch:** a slide switch in the battery line. The boards have no button (tare and hold are
  on the phone page), so nothing could wake them from deep sleep: the switch stays.
- **Battery sense:** 1 M / 1 M halves 4.8 V to 2.4 V, inside the ADC range. The 100 nF gives the ADC a low-impedance
  source. Draw: about 2.4 µA at 4.8 V.
- **Probes:** each probe connector gets a ferrite bead and 10 µF + 100 nF, so switching ripple stays out of the
  HX711 excitation (see [risks.md](risks.md), supply noise).

## Battery life (estimate, not measured)

| Load at 3.3 V, per board | Current |
|---|---|
| ESP32-S3, mostly in light sleep (wakes ~10× a second for a sample, 40–80 MHz when awake) | a few mA (to measure) |
| HX711 | ~1.5 mA |
| Load cell bridge (1 kΩ spoon-scale cell) | ~3.3 mA (a 350 Ω cell draws ~9.4 mA) |
| OLED, mostly black screen | ~5–20 mA |
| BLE link to the other board (100 ms connection interval, modem sleep between events) | ~1 mA (to measure) |
| Advertising for the phone while linked (every 417.5 ms) | ~0.2 mA (to measure) |
| **Total** | **~10–30 mA → ~0.035–0.1 W** |

The CPU figure is the uncertain one. Awake at 80 MHz the S3 draws ~20–30 mA; the firmware is
built to sleep between events (see below), but how much of the time it really sleeps has not been
measured yet. With it awake all the time, the total is ~30–55 mA (the earlier Arduino firmware).

AAA alkaline holds roughly 1.2 Wh per cell at this drain. With ~85 % converter efficiency:

| Pack | Energy | Sleeping CPU (~10–30 mA) | CPU awake (~30–55 mA) |
|---|---|---|---|
| **2× AAA** | ~2.4 Wh | ~20–60 h | ~11–20 h |
| **3× AAA** | ~3.6 Wh | ~30–90 h | ~17–30 h |

3× AAA also stays above the regulator's start-up voltage longer. A tension check takes minutes, so
either is enough with **auto-off**. Without it, a forgotten tool drains its cells in a few days.
Measure the real current on the v1 probes before choosing.

## What the firmware does for battery life

- **Light sleep between events.** Every task blocks until something happens (HX711 data ready, a
  BLE event, a timer), and ESP-IDF power management (`CONFIG_PM_ENABLE`, tickless idle)
  puts the chip in light sleep whenever all of them are blocked. Awake, the CPU runs at 80 MHz, the
  lowest clock BLE supports, and drops to 40 MHz when idle.
- **No wasted screen traffic.** A frame goes to the OLED only when it differs from the last one.
- **USB keeps it awake.** While a USB host is connected, the chip stays out of light sleep
  (`CONFIG_USJ_NO_AUTO_LS_ON_CONNECTION`), because the USB console doesn't work in light sleep. So
  battery current has to be measured on battery, with USB unplugged. `pm` in the console lists what
  holds the chip awake.

**Two-board link:** BLE, not Wi-Fi/ESP-NOW. ESP-NOW needs the Wi-Fi receiver on all the time
(~80–100 mA, a third of the battery life). BLE settings (`components/radio`, `sdkconfig.defaults`):

- **TX power −24 dBm,** the lowest. The boards pair at under a metre, and the phone is in the
  hand.
- **Connected:** one connection event every 100 ms, matching the HX711's 10 samples per second.
  Between events the controller modem-sleeps (`CONFIG_BT_CTRL_MODEM_SLEEP`). Its sleep clock is
  the main crystal, kept powered in light sleep so the link keeps its timing; a 32 kHz crystal on
  the PCB would save that current (see the to-dos).
- **Searching:** both boards advertise and scan. For 30 s after power-up or a lost link: advertise
  every 100 ms, scan 320 ms of every 1 s (link within ~1 s). After that, while the peer is off or
  away: advertise every 300 ms, scan 320 ms of every 10 s (3.2 % duty, link within ~10 s). Every
  scan window is longer than either advertising interval, so a window can't fall between the peer's
  adverts, whichever phase each board is in.
- **Linked:** no scanning. Each board advertises every 417.5 ms so the phone page can find it, also
  while a phone is connected (a new phone connection replaces the old one, so a reloaded page can
  always reconnect). The interval is deliberately not a multiple of the 100 ms connection interval:
  at 1000 ms every advert fell on the same slot as the peer link's connection event and kept being
  deferred, and the phone took up to a minute to connect. A connected phone is asked for the same
  100 ms interval (50–100 ms; the phone has the final say).

**Recommendation:** 3× AAA if the enclosure allows it, 2× AAA for the smallest handheld.

## Firmware to-dos for battery use

- **Measure first:** battery current per board on 2× and 3× AAA, linked and searching, with USB
  unplugged.
- Auto-off after a few idle minutes: HX711 power-down (also cuts the bridge excitation), OLED power
  save, BLE off, then deep sleep. With no button, only the power switch (or a reset) brings it back,
  so auto-off is a safety net for a forgotten tool, not the normal way to turn it off.
- Read the battery on GPIO1 and show a low-battery mark. Cut-off around 0.9 V per cell (alkaline).
- PCB: consider a 32.768 kHz crystal on the module's XTAL_32K pins, so the BLE controller can
  keep time in light sleep without the main crystal running.
