# firmware/

PlatformIO + the Arduino-ESP32 core, targeting any ESP32-S3 board (DevKitC-1, S3-Zero,
S3 Super Mini). `platformio.ini` is in the repo root and the sources are here, so open the repo
folder in VS Code and use the PlatformIO toolbar, or run `pio` from the root.

The display is chosen at build time, one env each:

| Env | Display |
|---|---|
| `oled091_i2c` | 0.91" SSD1306 128×32, I²C |
| `oled096_i2c` | 0.96" SSD1306 128×64, I²C |
| `oled13_spi` | 1.3" SH1106 128×64, 4-wire SPI |

```
pio run -e oled091_i2c -t upload    # use the board's native "USB" port
pio device monitor
```

With two boards plugged in, give the port: `--upload-port COMx` (or `upload_port` in the env).
`pio device list` shows both as `303A:1001`, with the board's MAC as the serial number.

**ESP32-S3 serial:** the console is on the chip's own USB (`ARDUINO_USB_CDC_ON_BOOT=1`).
On a DevKitC-1 that is the port marked **USB**, not **UART**. If upload doesn't start (or a
crashing firmware keeps rebooting), hold BOOT, tap RST, release BOOT.

**First-time setup:** the project pins esptool 4.8.1 (4.5 leaves the board in download mode after
upload on Windows), which needs one extra Python module in PlatformIO's environment:
`~/.platformio/penv/Scripts/python -m pip install intelhex`. If your board only has a USB-UART bridge, remove the two
`ARDUINO_USB_*` flags in `[env]`.

Pins are in `include/config.h` (wiring in [hardware/README.md](../hardware/README.md)).

| File | What |
|---|---|
| `include/config.h` | pins (one HX711 per board), filter and stability constants, default fixture geometry |
| `src/hx711.*` | minimal non-blocking HX711 driver (interrupt-safe bit-bang) |
| `src/channel.*` | one probe: moving window, tare, calibration, force → tension |
| `src/storage.*` | versioned, CRC-checked calibration in flash |
| `src/radio.*` | BLE link (NimBLE): share probe readings and tare between two boards |
| `src/display.*` | OLED: A / B / Δ, layout for 128×64 and 128×32 |
| `src/main.cpp` | loop, button, serial console |

## Display

```
A   14.82 N  =      '=' stable  '~' settling  'H' held
B   15.61 N  =
────────────────
Δ   -0.79    -5%    Δ = A − B, % of the mean
```

The 0.91" 128×32 panel shows the same three rows in a smaller font.
A **lower-case label** (`a`, `b`) means that value comes from the other board over the radio.

## Two boards (radio link)

Each board has one probe (HX711 on GPIO4/5) and gets the other belt from its peer over **BLE**
(no phone, no pairing): the boards find each other
by advertising, the one with the lower BLE address connects, and the radio then only wakes for
connection events every 50–100 ms. Linking takes a second or two after power-up.

- **Set each board's belt once:** `chan a` on one board, `chan b` on the other, then `save`.
  A fresh board defaults to A.
- Both screens show A, B and Δ. Each board calibrates its own probe (`cal`, `save` on that board).
- **Tare** (button or `tare`) zeroes both boards at once.
- If no packet arrives for 0.5 s, that channel shows `-- no hx --`.
- Boards only listen to the same `LINK_GROUP` (config.h). Give a second HX2 pair a different
  group. `show` prints the radio state and the board's MAC.
- If both boards are set to the same belt, each shows only its own and the other row stays empty.

## Serial console (115200)

```
chan a                this board's probe measures belt A (b for B); then save
tare [a|b]            zero both belts, or just one, on whichever board has it (probes unloaded)
cal 200               200 g resting on this probe's nose (probe upside down, nose up)
rig 9.81              this probe clamped on the rig belt, 1 kg hanging
fix 80 2.5            this probe's geometry s=80 mm, d=2.5 mm
show | save | load    save stores the belt letter and the calibration
stream                toggle CSV (ms,raw,TA,TB) for creep/noise logging
help
```

Button: **short press = tare**, **long press = hold** (freeze the display).

**Power-up tare:** like a kitchen scale, each board zeroes its probe at boot, so start with the
probes unloaded. The saved zero offset is only used if the HX711 doesn't answer in time.
`save` stores the calibration (counts/N, geometry, `k`) for the next boot.

## Status

Builds with PlatformIO for the ESP32-S3. **Not validated on hardware yet:** no noise, drift or
calibration data so far.
