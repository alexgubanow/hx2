# hardware/

Wiring, and later the v2 custom PCB. v1 is wired point to point inside the probe: an ESP32-S3 SuperMini,
an HX711 module and a 0.91" OLED, with short wires (assembly in [cad/README.md](../cad/README.md#assembly)).

## Wiring (v1, ESP32-S3)

Two identical boards, one probe each. Both use the same pins:

```
HX711    DOUT  → GPIO4      SCK → GPIO5
Power    3V3 → HX711 VCC/VDD, OLED VCC;   GND common
```

OLED: 0.91" SSD1306 128×32, I²C (4 pins), address 0x3C:

```
SDA → GPIO7      SCL → GPIO6      VCC → 3V3      GND → GND
```

Whether a board's probe is belt **A** or **B** is a setting, not wiring: `chan a` or `chan b` in
the serial console (or Setup on the phone page), then `save` (see
[firmware/README.md](../firmware/README.md#two-boards-ble-link)). The firmware reads only HX711
**input channel A** (A+/A−, gain 128); input B is unused.

GPIO1, 2 and 4..13 are free on the DevKitC-1, S3-Zero and S3 Super Mini. Don't use the strapping pins
(0, 3, 45, 46), USB (19/20), the flash/PSRAM pins (26..37) or UART0 (43/44).

Load cell to HX711: **E+ red, E− black, A− white, A+ green** (the usual
colors, but check your cell, because some swap A+/A− and that just flips the
sign). If tension reads negative, swap A+/A−. `cal` also handles the sign
automatically.

Pins are set in [`firmware/main/Kconfig.projbuild`](../firmware/main/Kconfig.projbuild) (menu "HX2").

### Half-bridge cells (3 wires)

Many spoon-scale cells are half bridges (E+, E−, signal). Complete the bridge with two
matched resistors at the HX711 board:

```
cell E+ (red)    ─┬──────────── HX711 E+
                  R1 1k
                  ├──────────── HX711 A−     mid-point reference
                  R2 1k
cell E− (black)  ─┴──────────── HX711 E−
cell S  (signal) ────────────── HX711 A+
```

- **R1 = R2:** a matched pair (0.1 % / 25 ppm metal film, or neighbours from the same reel).
  Keep them on the HX711 board with short leads.
- **Check with a meter first:** E+ to E− should be about twice one gauge (e.g. ~2 kΩ), and
  E+ to S about the same as S to E− (~1 kΩ each).
- **What you lose:** about half the signal of a full bridge, and more zero drift with temperature.
  Calibrate with the reference strip ([docs/measurement.md](../docs/measurement.md#calibration-per-probe-stored-on-its-board)),
  and tare before each measurement (phone page or `tare`).

## Notes

- Run the HX711s from 3.3 V (same logic level as the MCU). Put 10 µF + 100 nF at each module.
- The HX711 sits **inside the probe**, a few cm from the load cell, next to the ESP32-S3. Keep the
  wires short: SCK pulses are ~1 µs, and long wires round them off and pick up noise.
- PCB notes (ESP32-S3 module, hand assembly, analog layout) are in [docs/mcu.md](../docs/mcu.md);
  AAA power (v2) in [docs/power.md](../docs/power.md).
