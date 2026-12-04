#pragma once
#include <Arduino.h>

// ---- pins (ESP32-S3) ------------------------------------------------------
// All pins below exist on DevKitC-1, S3-Zero and S3 Super Mini. Avoids the
// strapping pins (0, 3, 45, 46), USB (19, 20), flash/PSRAM (26..37) and UART0 (43, 44).
// One HX711 per board. Whether it is belt A or B is a saved setting (`chan a|b`).
constexpr uint8_t PIN_HX_DOUT = 4;
constexpr uint8_t PIN_HX_SCK  = 5;
constexpr uint8_t PIN_BUTTON = 2;   // tactile switch to GND (RTC pin: can wake from deep sleep)

// OLED, I2C (0.91" / 0.96")
constexpr uint8_t PIN_SDA    = 8;   // S3 default I2C pins
constexpr uint8_t PIN_SCL    = 9;

// OLED, SPI (1.3" SH1106). Module labels: SDA = MOSI, SCL = SCK.
// CS is tied to GND on the module (the only device on the bus), so no CS pin.
constexpr uint8_t PIN_OLED_SCK  = 11;
constexpr uint8_t PIN_OLED_MOSI = 10;
constexpr uint8_t PIN_OLED_DC   = 12;
constexpr uint8_t PIN_OLED_RST  = 13;

// ---- measurement ----------------------------------------------------------
constexpr float    GRAVITY        = 9.80665f;
constexpr uint8_t  FILTER_LEN     = 8;      // samples in moving window (~0.8 s @ 10 SPS)
constexpr float    STABLE_SPREAD  = 0.15f;  // N of tension, max-min in window => "stable"
constexpr uint32_t HX_TIMEOUT_MS  = 500;    // no sample for this long => channel offline
constexpr uint8_t  CAL_SAMPLES    = 20;     // samples averaged for tare / calibration

// Default fixture geometry (see docs/measurement.md)
constexpr float DEFAULT_SPAN_MM = 80.0f;
constexpr float DEFAULT_DEFL_MM = 2.5f;

// ---- radio link (BLE, see radio.h) ------------------------------------------
constexpr uint8_t  LINK_GROUP        = 0;     // change on both boards to separate two HX2 pairs
constexpr uint32_t LINK_TIMEOUT_MS   = 500;   // no packet for this long => peer channel offline

// ---- power ----------------------------------------------------------------
constexpr uint32_t CPU_MHZ       = 80;   // lowest clock that BLE supports
constexpr uint32_t LOOP_SLEEP_MS = 1;    // per loop() pass; the CPU idles meanwhile

// ---- UI -------------------------------------------------------------------
constexpr uint32_t DRAW_INTERVAL_MS = 100;
constexpr uint32_t LONG_PRESS_MS    = 1000;
