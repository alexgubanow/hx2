#pragma once
// Push button to GND (internal pull-up). Short press and long press become events.
//
// Idle cost is zero: the pin is a low-level interrupt and a light-sleep wake source.
// A press disables that interrupt and starts a 20 ms polling timer for debounce and
// long-press timing; on release the timer stops and the interrupt is re-armed.

#include "esp_err.h"

namespace hx2::button {

esp_err_t start();

}  // namespace hx2::button
