#include "power.hpp"

#include "esp_check.h"
#include "esp_pm.h"
#include "esp_sleep.h"

namespace power {
namespace {
constexpr const char* TAG = "power";
}

esp_err_t init(const Config& cfg) {
    // GPIO wake sources (HX711 DOUT, button) are enabled per pin by their drivers.
    ESP_RETURN_ON_ERROR(esp_sleep_enable_gpio_wakeup(), TAG, "GPIO wake");

    const esp_pm_config_t pm = {
        .max_freq_mhz = cfg.max_cpu_mhz,
        .min_freq_mhz = cfg.min_cpu_mhz,
        .light_sleep_enable = true,
    };
    return esp_pm_configure(&pm);
}

}  // namespace power
