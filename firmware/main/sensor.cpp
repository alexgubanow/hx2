#include "sensor.hpp"

#include "config.hpp"
#include "events.hpp"
#include "hx711.hpp"
#include "sdkconfig.h"

namespace hx2::sensor {

static hx711::Hx711 adc;

static void task(void*) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        int32_t raw;
        if (!adc.read(raw)) continue;
        Event e{.type = Event::Type::Sample, .sample = {raw, now_ms()}};
        events::post(e);
    }
}

esp_err_t start() {
    TaskHandle_t handle;
    if (xTaskCreatePinnedToCore(task, "sensor", config::kSensorTaskStack, nullptr, config::kSensorTaskPrio, &handle,
                                config::kAppCore) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return adc.init({.dout = static_cast<gpio_num_t>(CONFIG_HX2_PIN_HX711_DOUT),
                     .sck = static_cast<gpio_num_t>(CONFIG_HX2_PIN_HX711_SCK)},
                    handle);
}

}  // namespace hx2::sensor
