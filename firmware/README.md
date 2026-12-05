# firmware/

ESP-IDF 6.1 on the ESP32-S3, built with PlatformIO (`framework = espidf`). `platformio.ini` is in
the repo root, so open the repo folder in VS Code and use the PlatformIO toolbar, or run `pio` from
the root. The first build downloads ESP-IDF and its tools (several minutes).

## Build and flash

The display is chosen at build time, one env each:

| Env | Display | PoC board |
|---|---|---|
| `oled091_i2c` | 0.91" SSD1306 128×32, I²C | COM6 |
| `oled096_i2c` | 0.96" SSD1306 128×64, I²C | (none) |
| `oled13_spi` | 1.3" SH1106 128×64, 4-wire SPI, CS tied to GND | COM7 |

```
pio run -e oled091_i2c -t upload     # board's native USB port
pio device monitor -e oled091_i2c
```

The COM ports of the two PoC boards are set in `platformio.ini` (Windows keeps one COM number per
board). `pio device list` shows each board as `303A:1001` with its MAC as the serial number.

**Configuration:**

| File | What |
|---|---|
| `sdkconfig.defaults` (repo root) | shared: flash size, power management, BLE controller, console |
| `firmware/sdkconfig/<env>.defaults` | the display choice for that env |
| `firmware/main/Kconfig.projbuild` | the project's options: display, pins, link group (`pio run -e <env> -t menuconfig`, menu "HX2") |
| `firmware/main/config.hpp` | application constants: filter, timings, task priorities, CPU clock |

The build generates `sdkconfig.<env>` in the repo root from these (ignored by git). **After editing
a `.defaults` file, delete the generated `sdkconfig.<env>`**, or the change is not picked up.
u8g2 comes from the ESP-IDF component manager (`firmware/components/display/idf_component.yml`),
pinned in `dependencies.lock` and downloaded to `managed_components/`.

**Recovery:** if upload doesn't start, or a crashing firmware keeps rebooting, hold BOOT, tap RST,
release BOOT, then upload.

## Layout

Hardware drivers and pure logic are components with no knowledge of the app; `main/` wires them
together.

| Path | What |
|---|---|
| `components/hx711` | HX711 driver: data-ready interrupt (also a light-sleep wake source), 25-pulse read |
| `components/probe` | one probe, no hardware: moving window, stability, calibration, fixture math |
| `components/settings` | belt letter and calibration in NVS, one versioned record |
| `components/power` | dynamic frequency scaling and automatic light sleep |
| `components/display` | u8g2 on the ESP-IDF I²C / SPI master drivers; sends a frame only when it changed |
| `components/peerlink` | BLE link to the other board (NimBLE): discovery, connection, readings and tare |
| `main/app.*` | the application task: all state, events, captures, screen |
| `main/events.*` | the app task's event queue |
| `main/sensor.*` | sensor task: HX711 interrupt → sample event |
| `main/button.*` | button: interrupt, then a 20 ms poll while pressed; short and long press events |
| `main/console.*` | serial console commands (esp_console REPL) |
| `main/output.*` | non-blocking console output (see below) |
| `main/ui.*` | screen layout |
| `main/app_main.cpp` | start-up: wires the components together |

## Architecture

Event-driven: every task sleeps until something happens, so the chip can drop into light sleep
whenever nothing is pending.

```
HX711 DOUT ─irq─► sensor task ──┐
button ─────irq─► button poll ──┤
BLE (NimBLE host task) ─────────┼─► event queue ─► app task ─► screen, BLE publish, console text
console REPL task ──────────────┘    (commands)
```

- **One owner for all state:** the app task. The others only post events, so nothing needs a lock.
  Console commands wait for the app task's answer.
- **Cores:** CPU0 runs only the BLE controller and the NimBLE host. Everything else runs on
  CPU1 and is set up from CPU1, so that the drivers' interrupts (console, I²C/SPI, GPIO) are
  allocated there as well. With the USB console's interrupt on CPU0, the BLE controller's
  interrupt starved that core during scanning until the interrupt watchdog reset the chip
  (ESP-IDF 6.1.1).
- **Console output never blocks:** with no terminal reading the USB port, each write to it waits up
  to 50 ms. So logs and command output go into a RAM ring buffer that a low-priority task drains;
  if it is full, text is dropped (`show` prints the count), not waited for.
- **Power:** CPU at 80 MHz when busy, 40 MHz idle, light sleep when every task is blocked. Wake
  sources: HX711 data ready (~10 times a second), the button, timers and the BLE controller. While a
  USB host is connected the chip stays out of light sleep, so the console keeps working; on battery
  it sleeps. See [docs/power.md](../docs/power.md).

## Display

Two rows, one per belt: the letter and the tension in N, over a bar. The notch at the centre of
each row is the middle of the target range.

```
coarse (more than 20 % from the middle): bar fills from the left; half width = target
│██████████████        ╻             A  21.3 │

fine (within ±20 %): bar grows out of the notch; left = under, right = over
│                ███████╻             A  39.2 │

on target (inside the target range): no bar, frame around the row
┌────────────────────────────────────────────┐
│                       ╻             A  42.1 │
└────────────────────────────────────────────┘
```

The text is drawn inverted over the bar. A **lower-case letter** (`a`, `b`) means that value comes
from the other board; `--` means no reading (this board's HX711 not answering, or nothing from the
peer in the last 0.5 s). Long press (hold) freezes the screen. Same layout on the 0.91" 128×32
panel, in a smaller font.

**Target range:** `target 6mm` (GT2 6 mm: 6–7 lbf, 26.7–31.1 N), `target 9mm` (GT2 9 mm: 9–10 lbf,
40.0–44.5 N, the default), `target <min> <max>` in N, or `target <N>` for N ±3 %. Setting it on
either board sets and saves it on both. Presets and the ±20 % fine zone are in
`main/config.hpp`. Where the preset values come from (Gates' tensioning tables):
[docs/measurement.md](../docs/measurement.md#target-tension).

## Two boards (BLE link)

Each board has one probe (HX711 on GPIO4/5) and gets the other belt from its peer over BLE (no
phone, no pairing). Both advertise and scan; the board with the lower BLE address connects. The
link forms about a second after power-up.

- **Set each board's belt once:** `chan a` on one board, `chan b` on the other, then `save`. A fresh
  board defaults to A.
- Each board calibrates its own probe (`cal`, `save` on that board).
- **Tare** (button or `tare`) zeroes both boards at once. **Target** (`target`) is set on both too.
- Boards only link within the same link group (Kconfig, default 0). Give a second HX2 pair nearby a
  different group.
- If both boards are set to the same belt, each shows only its own and the other row stays empty.

Radio timing (`components/peerlink`): TX power −24 dBm (the boards are under a metre apart).
Connected, the radio wakes every 100 ms for a connection event and the controller sleeps in
between. Unlinked, the boards search fast for 30 s (link within ~1 s), then slowly (link within
~10 s) until the peer is back.

## Serial console

```
chan a                this board's probe measures belt A (b for B); then save
tare [a|b]            zero both belts, or just one, on whichever board has it (probes unloaded)
cal 200               200 g resting on this probe's nose (probe upside down, nose up)
rig 9.81              this probe clamped on the rig belt, 1 kg hanging
fix 80 2.5            this probe's geometry s=80 mm, d=2.5 mm
target 9mm            target range: 6mm | 9mm | <N> | <min_N> <max_N>; sets and saves both boards
show                  calibration, target, live values, link, chip temperature, dropped console text
save | load           store / reload the belt letter and the calibration
stream                toggle CSV (ms,raw,TA,TB) for creep/noise logging
pm                    power-management locks (what keeps the chip awake)
help
```

Button: **short press = tare**, **long press = hold** (freeze the display).

**Power-up tare:** like a kitchen scale, each board zeroes its probe at boot, so start with the
probes unloaded. If the HX711 doesn't answer within 1.5 s, the saved offset stays.

## Status

Runs on the two PoC boards (ESP32-S3 Super Mini): BLE link, tare across boards, hold, console.
Soak-tested for several minutes with repeated link drops. Chip temperature 44–47 °C (the earlier
Arduino firmware ran at 62–67 °C). **Not yet measured:** battery current, noise and drift,
calibration.
