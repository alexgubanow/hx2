#pragma once
// Application constants. Board-specific choices (display, pins, link group) are in
// Kconfig (Kconfig.projbuild), everything else is here.

#include <cstdint>
#include "probe.hpp"

namespace hx2::config {

constexpr float kGravity = 9.80665f;

// Measurement
constexpr probe::Params kProbe = {
    .window = 8,              // ~0.8 s at 10 SPS
    .stable_spread_n = 0.15f, // N of tension, max-min over the window
    .timeout_ms = 500,        // no sample for this long => probe offline
};
constexpr uint8_t  kCaptureSamples   = 20;     // averaged for tare / calibration (~2 s)
constexpr uint32_t kCaptureTimeoutMs = 1500;   // capture gives up after this long without a sample
constexpr uint32_t kPeerTimeoutMs    = 500;    // peer reading older than this => shown offline

// UI
constexpr uint32_t kDrawIntervalMs = 100;
constexpr uint32_t kIdleTickMs     = 250;   // app wakes at least this often (peer timeouts)
constexpr uint32_t kButtonPollMs   = 20;    // while the button is held
constexpr uint32_t kDebounceMs     = 30;
constexpr uint32_t kLongPressMs    = 1000;

// Power
constexpr int kCpuMaxMhz = 80;   // lowest clock BLE runs at; plenty for 10 SPS
constexpr int kCpuMinMhz = 40;   // XTAL clock when idle, before light sleep

// Cores. CPU0 belongs to the BLE controller and NimBLE host. Everything of ours runs on
// CPU1, and the hardware is set up from CPU1 so that its interrupts are allocated there
// too: an interrupt-heavy driver sharing CPU0 with the controller (seen with the USB
// console on ESP-IDF 6.1.1) can starve that core until the interrupt watchdog fires.
constexpr int kAppCore = 1;

// Tasks (higher number = higher priority)
constexpr uint32_t kSensorTaskPrio  = 6;
constexpr uint32_t kAppTaskPrio     = 4;
constexpr uint32_t kOutputTaskPrio  = 1;   // console text: whenever nothing else runs
constexpr uint32_t kSensorTaskStack = 3072;
constexpr uint32_t kAppTaskStack    = 6144;
constexpr uint32_t kEventQueueLen   = 16;

}  // namespace hx2::config
