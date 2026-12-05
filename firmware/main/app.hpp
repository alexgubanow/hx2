#pragma once
// The application task: owns this board's probe, its settings and everything on screen.
// Driven only by events (events.hpp); blocks on the queue between them, so the chip can
// light-sleep whenever no sample, button press, radio packet or command is pending.

#include "esp_err.h"
#include "settings.hpp"

namespace hx2::app {

// loaded: data came from NVS (else it holds defaults). Starts with a power-up tare.
esp_err_t start(const settings::Data& data, bool loaded);

}  // namespace hx2::app
