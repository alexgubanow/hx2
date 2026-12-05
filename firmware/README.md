# firmware/

ESP-IDF 6.1 on the ESP32-S3, built with PlatformIO (`framework = espidf`). `platformio.ini` is in
the repo root, so open the repo folder in VS Code and use the PlatformIO toolbar, or run `pio` from
the root. The first build downloads ESP-IDF and its tools (several minutes).

## Build and flash

Both boards run the same firmware, for a 0.91" SSD1306 128×32 I²C OLED. Which belt a board
measures is a saved setting (`chan`, or Setup on the phone page), so there is one env, `hx2`.

```
pio run -t upload --upload-port COM6     # board's native USB port
pio device monitor --port COM6
```

With one board plugged in, `--upload-port` can be left out. `pio device list` shows each board as
`303A:1001` with its MAC as the serial number (Windows keeps one COM number per board).

**Configuration:**

| File | What |
|---|---|
| `sdkconfig.defaults` (repo root) | shared: flash size, power management, BLE controller, console |
| `firmware/main/Kconfig.projbuild` | the project's options: pins, link group (`pio run -t menuconfig`, menu "HX2") |
| `firmware/main/config.hpp` | application constants: filter, timings, task priorities, CPU clock |

The build generates `sdkconfig.hx2` in the repo root from these (ignored by git). **After editing
`sdkconfig.defaults`, delete the generated `sdkconfig.hx2`**, or the change is not picked up.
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
| `components/display` | 0.91" SSD1306 on u8g2 and the ESP-IDF I²C master driver; sends a frame only when it changed |
| `components/radio` | BLE (NimBLE): link to the other board (discovery, readings, tare, target) and the phone's GATT service (`app_service.c`) |
| `main/app.*` | the application task: all state, events, captures, screen |
| `main/events.*` | the app task's event queue |
| `main/sensor.*` | sensor task: HX711 interrupt → sample event |
| `main/console.*` | serial console commands (esp_console REPL) |
| `main/output.*` | non-blocking console output (see below) |
| `main/ui.*` | screen layout |
| `main/app_main.cpp` | start-up: wires the components together |

## Architecture

Event-driven: every task sleeps until something happens, so the chip can drop into light sleep
whenever nothing is pending.

```
HX711 DOUT ─irq─► sensor task ──┐
BLE: other board, phone ────────┼─► event queue ─► app task ─► screen, BLE (peer, phone), console text
console REPL task ──────────────┘    (commands)
```

- **One owner for all state:** the app task. The others only post events, so nothing needs a lock.
  Commands from the console and the phone are the same `Command`; the app answers each one (the
  console task waits for it, the phone gets a notification).
- **Cores:** CPU0 runs only the BLE controller and the NimBLE host. Everything else runs on
  CPU1 and is set up from CPU1, so that the drivers' interrupts (console, I²C, GPIO) are
  allocated there as well. With the USB console's interrupt on CPU0, the BLE controller's
  interrupt starved that core during scanning until the interrupt watchdog reset the chip
  (ESP-IDF 6.1.1).
- **Console output never blocks:** with no terminal reading the USB port, each write to it waits up
  to 50 ms. So logs and command output go into a RAM ring buffer that a low-priority task drains;
  if it is full, text is dropped (`show` prints the count), not waited for.
- **Power:** CPU at 80 MHz when busy, 40 MHz idle, light sleep when every task is blocked. Wake
  sources: HX711 data ready (~10 times a second), timers and the BLE controller. While a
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
peer in the last 0.5 s). Hold (phone or `hold`) freezes the screen. **Calibration mode** (phone or
`calmode`) shows this board's probe as the force on its nose in grams (`A 200.0g`, no bar), to check
`cal` with known masses; the other belt stays in tension. It is not saved: power-up is always
tension.

**Target range:** `target 6mm` (GT2 6 mm: 7.6–9.2 N), `target 9mm` (GT2 9 mm: 11.4–13.7 N, the
default), `target <min> <max>` in N, or `target <N>` for N ±3 %. The presets are the Voron rule, 110 Hz
plucked over 150 mm (105–115 Hz). Setting it on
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
- **Tare** (phone or `tare`) zeroes both boards at once. **Target** is set on both too.
- Boards only link within the same link group (Kconfig, default 0). Give a second HX2 pair nearby a
  different group.
- If both boards are set to the same belt, each shows only its own and the other row stays empty.

Radio timing (`components/radio`): TX power −24 dBm (the boards are under a metre apart).
Connected, the radio wakes every 100 ms for a connection event and the controller sleeps in
between. Unlinked, the boards search fast for 30 s (link within ~1 s), then slowly (link within
~10 s) until the peer is back. Linked, each board advertises every 417.5 ms for the phone.

## Phone

[app/index.html](../app/index.html) is the controller: there are no buttons on the boards. It connects
to either board (named `HX2 A` / `HX2 B` in the device list; the page then shows its BLE address), shows both belts with the same bars as the OLED, and
sends tare, hold, target, belt letter, calibration and save. The board it is connected to passes
tare and target on to the other board, as the console does. One phone per board at a time: a new
connection replaces the old one (a reloaded page, or a phone that kept the old link open).

The service is in `components/radio/app_service.c`; its header comment is the protocol (live
readings as notifications, binary commands answered by a notification, a status text that is the
`show` output). There is no pairing: anything within BLE range (a few metres at −24 dBm) can
connect. How to open the page: [app/README.md](../app/README.md).

## Serial console

```
chan a                this board's probe measures belt A (b for B); then save
tare [a|b]            zero both belts, or just one, on whichever board has it (probes unloaded)
cal 200               200 g resting on this probe's nose (probe upside down, nose up; readings are
                      unsigned, so the mass and a belt may press the nose either way)
rig 9.81              this probe clamped on the rig belt, 1 kg hanging
fix 80 2.5            this probe's geometry s=80 mm, d=2.5 mm
target 9mm            target range: 6mm | 9mm | <N> | <min_N> <max_N>; sets and saves both boards
hold [on|off]         freeze the display (toggle without an argument)
calmode [on|off]      calibration mode: this probe's row shows nose force in grams, no bar
show                  calibration, target, live values, link, chip temperature, dropped console text
save | load           store / reload the belt letter and the calibration
stream                toggle CSV (ms,raw,TA,TB) for creep/noise logging
pm                    power-management locks (what keeps the chip awake)
help
```

**Power-up tare:** like a kitchen scale, each board zeroes its probe at boot, so start with the
probes unloaded. If the HX711 doesn't answer within 1.5 s, the saved offset stays.

## Status

Runs on the two PoC boards (ESP32-S3 Super Mini): BLE link, tare across boards, hold, console.
Phone service tested from a PC BLE client against both boards (live readings, every command,
status text, rejected commands) while the boards stayed linked.
Soak-tested for several minutes with repeated link drops. Chip temperature 44–47 °C (the earlier
Arduino firmware ran at 62–67 °C). **Not yet measured:** battery current, noise and drift,
calibration.
