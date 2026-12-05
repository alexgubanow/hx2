# MCU

**Decision:**

- **Proof of concept:** ESP32-S3 dev boards (DevKitC-1, S3-Zero or S3 Super Mini), on hand since 2026-12.
- **Custom PCB:** an **ESP32-S3 module**, the same chip as the PoC, so the firmware carries over unchanged.
- **Power:** 2 or 3 AAA cells through a buck-boost regulator. See [power.md](power.md).
- **Assembly:** the PCB is hand-assembled, so parts can come from DigiKey as well as LCSC.

## Why an ESP32-S3 module

| Need | ESP32-S3 module |
|---|---|
| **Same firmware as the PoC** | ESP-IDF, same pins and build as the dev boards |
| **No RF or flash design** | The module has the flash, crystal, RF matching and antenna, all pre-certified. The PCB only adds power, USB and connectors |
| **USB** | Native USB (GPIO19/20) for flashing and the serial console. No USB-UART chip and no auto-reset circuit needed |
| **Headroom** | 2× 240 MHz cores (run at 80 MHz to save power), 512 KB SRAM, ~36 usable GPIO (needs about 10) |
| **Battery** | Deep sleep with button wake gives a soft power switch. See [power.md](power.md) |
| **Later** | BLE or Wi-Fi readout and logging come for free (roadmap item) |

### Which module

| Module | Size | Pads | Hand assembly |
|---|---|---|---|
| **ESP32-S3-WROOM-1-N8** (recommended) | 18 × 25.5 mm | castellated edge pads + a ground pad underneath | edge pads with an iron. Ground pad: hot air, or a large via under it soldered from the back |
| ESP32-S3-MINI-1-N8 | 15.4 × 20.5 mm | LGA, all pads underneath | stencil and reflow or hot air only |

Use the **N8** (8 MB flash, no PSRAM) to match the dev board build (`esp32-s3-devkitc-1`). PSRAM isn't needed,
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
  on every layer, even if the radio stays off for now.
- **Debug:** not needed. The S3's USB also carries JTAG.

## Pins (PoC and PCB)

Defaults from [`firmware/main/Kconfig.projbuild`](../firmware/main/Kconfig.projbuild) (menu "HX2", changeable
per build). All exist on the DevKitC-1, S3-Zero, S3 Super Mini and the modules.

| Function | GPIO |
|---|---|
| HX711 DOUT / SCK (one probe per board) | 4 / 5 |
| Button (tare / hold, wake from sleep) | 2 |
| OLED I²C SDA / SCL | 8 / 9 |
| OLED SPI SCK / MOSI / DC / RES (CS tied to GND) | 11 / 10 / 12 / 13 |
| Battery voltage (planned) | 1 (ADC1) |

Avoid the strapping pins (0, 3, 45, 46), USB (19, 20), flash/PSRAM (26..37) and UART0 (43, 44).

## Considered and dropped

- **RP2040 / RP2354A:** the original plan (Pi Pico PoC, RP2354A PCB). Dropped when the PoC moved to ESP32-S3
  boards: keeping one chip family avoids maintaining two firmware ports, and the module removes the
  crystal, flash and core-regulator layout the RP2354A needed.
- **STM32 with crystal-less USB** (F042, F072, C071): costs more for less headroom in stock, no drag-and-drop
  flashing. Cheap STM32s in stock (G031, C011, F030) have **no USB**.
- **Bare ESP32-S3 chip:** needs external flash, a 40 MHz crystal and RF layout. The module costs a few euros more
  and removes all of that.

## HX711 timing

Each board has one HX711, running on its own oscillator at about 10 SPS. DOUT going low (data
ready) is an interrupt and a light-sleep wake source, so the chip sleeps between conversions and the
sensor task reads each one as it arrives. Each read is 25 SCK pulses, about 50 µs, inside a FreeRTOS
critical section: if SCK stays high for more than 60 µs, the HX711 powers down. Use **10 SPS** mode
(RATE pin low): much lower noise than 80 SPS, and it rejects 50/60 Hz mains.

The firmware is ESP-IDF with FreeRTOS tasks, event-driven so the chip can light-sleep between
events. CPU0 is left to BLE; everything else runs on CPU1. See [firmware/README.md](../firmware/README.md).

## PCB analog notes

- **HX711 placement:** each HX711 sits in its probe head. Only VCC, GND, DOUT and SCK go down the cable.
- **On the board:** feed the probe connector through a ferrite bead with 10 µF + 100 nF after it,
  so the buck-boost ripple doesn't reach the HX711 excitation. Keep the connectors away from USB,
  the regulator's inductor and the OLED lines.
