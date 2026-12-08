# MCU

- **v1:** an ESP32-S3 SuperMini inside each probe (the probe's right bay is made for it), powered over
  USB-C. Any ESP32-S3 board runs the firmware, but only the SuperMini fits the probe.
- **v2 (planned):** a custom PCB with an **ESP32-S3 module**, the same chip, so the firmware carries over
  unchanged. Battery power: [power.md](power.md).

The pins below apply to both. The rest of the page is the v2 PCB design.

## Why an ESP32-S3 module

| Need | ESP32-S3 module |
|---|---|
| **Same firmware as v1** | ESP-IDF, same pins and build as the SuperMini boards |
| **No RF or flash design** | The module has the flash, crystal, RF matching and antenna, all pre-certified. The PCB only adds power, USB and connectors |
| **USB** | Native USB (GPIO19/20) for flashing and the serial console. No USB-UART chip and no auto-reset circuit needed |
| **Headroom** | 2× 240 MHz cores (run at 80 MHz to save power), 512 KB SRAM, ~36 usable GPIO (needs about 10) |
| **Battery** | Light sleep between samples, BLE at the lowest TX power. See [power.md](power.md) |
| **BLE** | Board-to-board link and the phone page, no extra parts |

### Which module

| Module | Size | Pads | Hand assembly |
|---|---|---|---|
| **ESP32-S3-WROOM-1-N8** (recommended) | 18 × 25.5 mm | castellated edge pads + a ground pad underneath | edge pads with an iron. Ground pad: hot air, or a large via under it soldered from the back |
| ESP32-S3-MINI-1-N8 | 15.4 × 20.5 mm | LGA, all pads underneath | stencil and reflow or hot air only |

Use a variant without PSRAM (**N4** or **N8**). The build (`platformio.ini`) assumes 4 MB of flash, as on the
SuperMini, so either works. PSRAM isn't needed,
and the octal-PSRAM variants (R8) use up GPIO33..37.

### Parts the module still needs

Follow Espressif's *ESP32-S3-WROOM-1 datasheet* reference schematic:

- **3.3 V decoupling:** 22 µF + 100 nF close to the module's 3V3 pin.
- **EN:** 10 k pull-up to 3.3 V and 1 µF to GND (RC power-on delay), plus a **RST** button to GND.
- **BOOT:** a button from GPIO0 to GND. Only needed to recover a board whose firmware breaks USB;
  normal flashing over native USB doesn't need it.
- **USB-C:** D− to GPIO19, D+ to GPIO20, directly. 5.1 k pull-downs on CC1 and CC2, and a USB ESD
  diode array (e.g. USBLC6-2) at the connector.
- **Antenna keep-out:** put the module's antenna end over the board edge or over a copper-free area
  on every layer (the boards link over BLE).
- **Debug:** not needed. The S3's USB also carries JTAG.

## Pins (v1 and the v2 PCB)

Defaults from [`firmware/main/Kconfig.projbuild`](../firmware/main/Kconfig.projbuild) (menu "HX2", changeable
per build). All exist on the DevKitC-1, S3-Zero, S3 Super Mini and the modules.

| Function | GPIO |
|---|---|
| HX711 DOUT / SCK (one probe per board) | 4 / 5 |
| OLED (0.91" SSD1306, I²C) SDA / SCL | 7 / 6 |
| Battery voltage (v2) | 1 (ADC1) |

Avoid the strapping pins (0, 3, 45, 46), USB (19, 20), flash/PSRAM (26..37) and UART0 (43, 44).

## Other chips considered

- **RP2040 / RP2354A:** no radio, so the two probes would need a cable or a second chip to link, and the PCB
  would need its own crystal, flash and core-regulator layout.
- **STM32 with crystal-less USB** (F042, F072, C071): more expensive for less headroom, and no radio either.
  The cheap ones (G031, C011, F030) have no USB.
- **Bare ESP32-S3 chip:** needs external flash, a 40 MHz crystal and RF layout. The module costs a few euros more
  and removes all of that.

## HX711 timing

Each board has one HX711, running on its own oscillator at about 10 SPS. DOUT going low (data
ready) is an interrupt and a light-sleep wake source, so the chip sleeps between conversions and the
sensor task reads each one as it arrives. Each read is 25 SCK pulses, about 50 µs, inside a FreeRTOS
critical section: if SCK stays high for more than 60 µs, the HX711 powers down. Use **10 SPS** mode
(RATE pin low): much lower noise than 80 SPS, and it rejects 50/60 Hz mains.

## PCB analog notes

- Feed the HX711 through a ferrite bead with 10 µF + 100 nF after it, so the buck-boost ripple doesn't
  reach the load cell's excitation. Keep the HX711 and the cell wires away from USB, the regulator's
  inductor and the OLED lines.
