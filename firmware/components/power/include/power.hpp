#pragma once
// Power management: dynamic frequency scaling and automatic light sleep.
//
// With tickless idle (sdkconfig.defaults), the chip light-sleeps whenever every task is
// blocked and no driver holds a power-management lock. Wake sources: GPIO (HX711 data
// ready, button), timers, and the BLE controller's own events (modem sleep).
// While the USB console is connected the chip stays awake (USJ_NO_AUTO_LS_ON_CONNECTION),
// because USB-Serial-JTAG stops working in light sleep.

#include "esp_err.h"

namespace power {

struct Config {
    int max_cpu_mhz;   // while a task is busy
    int min_cpu_mhz;   // with no locks held, before light sleep kicks in
};

esp_err_t init(const Config& cfg);

}  // namespace power
