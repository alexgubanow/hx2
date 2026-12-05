#pragma once
// Sensor task: sleeps until the HX711 signals a conversion (data-ready interrupt, which
// also wakes the chip from light sleep), reads it and posts an Event::Sample.

#include "esp_err.h"

namespace hx2::sensor {

esp_err_t start();

}  // namespace hx2::sensor
