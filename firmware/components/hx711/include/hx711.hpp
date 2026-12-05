#pragma once
// HX711 24-bit load cell ADC: input channel A, gain 128.
//
// DOUT going low means a conversion is ready. It is configured as a low-level interrupt
// and as a light-sleep wake source, so the CPU can sleep between conversions (10 SPS)
// and still pick up each one promptly. The interrupt notifies a task, which calls read().

#include <cstdint>
#include "driver/gpio.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace hx711 {

class Hx711 {
public:
    struct Config {
        gpio_num_t dout;
        gpio_num_t sck;
    };

    // notify: task that gets one xTaskNotifyGive per ready conversion.
    // The shared GPIO ISR service (gpio_install_isr_service) must be installed first.
    esp_err_t init(const Config& cfg, TaskHandle_t notify);

    // Clock out one conversion and re-arm the ready interrupt. Call after the notification.
    // Returns false if DOUT wasn't low (no conversion ready).
    bool read(int32_t& out);

    void power_down();   // SCK high for > 60 us; also switches off the bridge excitation
    void power_up();     // SCK low; the chip restarts on channel A, gain 128

private:
    static void on_ready(void* arg);

    Config       cfg_{};
    TaskHandle_t notify_ = nullptr;
    portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
};

}  // namespace hx711
