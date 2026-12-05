# hardware/

Wiring, schematic and, after the PoC, the custom PCB. v0 is a breadboard
build on an ESP32-S3 dev board.

## Wiring (v0, ESP32-S3)

Two identical boards, one probe each. Both use the same pins:

```
HX711    DOUT  → GPIO4      SCK → GPIO5
Button   TARE  → GPIO2 ─┤├─ GND            (internal pull-up)
Power    3V3 → HX711 VCC/VDD, OLED VCC;   GND common
```

OLED, one of:

```
0.91" / 0.96" I²C (4 pins)       1.3" SPI (7 pins: GND VCC SCL SDA RES DC CS)
  SDA → GPIO8                      SCL (clock)  → GPIO11
  SCL → GPIO9                      SDA (data)   → GPIO10
                                   CS           → GND (tied low, no wire to the board)
                                   DC           → GPIO12
                                   RES          → GPIO13
```

Build the matching env (`oled091_i2c`, `oled096_i2c` or `oled13_spi`, see
[firmware/README.md](../firmware/README.md)). On the SPI module, "SCL/SDA" are just the clock and data
labels: it is not I²C. CS is active-low: tie it to **GND**, never to 3.3 V (high deselects the
panel and it ignores everything). That's fine because the OLED is the only device on this bus;
the firmware then frames bytes by clock count alone, so keep the SPI wires short. Some 1.3" modules ship in I²C mode (a jumper or resistor on the back);
check that yours is set to 4-wire SPI.

Whether a board's probe is belt **A** or **B** is a setting, not wiring: `chan a` or `chan b` in
the serial console, then `save` (see [firmware/README.md](../firmware/README.md#two-boards-ble-link)).

GPIO1, 2 and 4..13 are free on the DevKitC-1, S3-Zero and S3 Super Mini. Don't use the strapping pins
(0, 3, 45, 46), USB (19/20), the flash/PSRAM pins (26..37) or UART0 (43/44).

Load cell to HX711: **E+ red, E− black, A− white, A+ green** (the usual
colors, but check your cell, because some swap A+/A− and that just flips the
sign). If tension reads negative, swap A+/A−. `cal` also handles the sign
automatically.

Pins are set in [`firmware/main/Kconfig.projbuild`](../firmware/main/Kconfig.projbuild) (menu "HX2").

"A" and "B" are the two **probes** (belts), each with its own HX711 board and ESP32-S3. On every HX711
the firmware reads only **input channel A** (pins A+/A−, gain 128). Input B is unused.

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
  Calibrate with `cal`, and tare before each measurement (button).

## Notes

- Run the HX711s from 3.3 V (same logic level as the MCU). Put 10 µF + 100 nF at each module.
- **Decided:** each HX711 sits **inside its probe head**, a few cm from the load cell.
  The cable to the main unit carries only VCC, GND, DOUT, SCK (GX12/JST connector).
  Put 10 µF + 100 nF at the HX711 end of the cable. Keep cables ≤1 m, because SCK pulses are
  ~1 µs and long cables round them off.
- PCB notes (ESP32-S3 module, hand assembly, analog layout) are in [docs/mcu.md](../docs/mcu.md);
  AAA power in [docs/power.md](../docs/power.md).
