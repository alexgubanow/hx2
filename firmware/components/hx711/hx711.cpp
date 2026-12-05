#include "hx711.hpp"

#include "esp_check.h"
#include "esp_rom_sys.h"
#include "esp_sleep.h"

namespace hx711 {
namespace {
constexpr const char* TAG = "hx711";
}

esp_err_t Hx711::init(const Config& cfg, TaskHandle_t notify) {
    cfg_ = cfg;
    notify_ = notify;

    gpio_config_t sck = {};
    sck.pin_bit_mask = 1ULL << cfg.sck;
    sck.mode = GPIO_MODE_OUTPUT;
    ESP_RETURN_ON_ERROR(gpio_config(&sck), TAG, "SCK pin");
    gpio_set_level(cfg.sck, 0);

    // Pull-up: an unplugged HX711 then reads "not ready" instead of a floating pin that
    // looks ready. DOUT is push-pull, so the pull-up is harmless when it is connected.
    gpio_config_t dout = {};
    dout.pin_bit_mask = 1ULL << cfg.dout;
    dout.mode = GPIO_MODE_INPUT;
    dout.pull_up_en = GPIO_PULLUP_ENABLE;
    dout.intr_type = GPIO_INTR_LOW_LEVEL;
    ESP_RETURN_ON_ERROR(gpio_config(&dout), TAG, "DOUT pin");

    ESP_RETURN_ON_ERROR(gpio_isr_handler_add(cfg.dout, on_ready, this), TAG, "ISR handler");
    ESP_RETURN_ON_ERROR(gpio_wakeup_enable(cfg.dout, GPIO_INTR_LOW_LEVEL), TAG, "wake source");
    return ESP_OK;
}

void Hx711::on_ready(void* arg) {
    auto* self = static_cast<Hx711*>(arg);
    // Level interrupt: keep it off until read() has taken the sample and DOUT is high again.
    gpio_intr_disable(self->cfg_.dout);
    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR(self->notify_, &woken);
    portYIELD_FROM_ISR(woken);
}

bool Hx711::read(int32_t& out) {
    const bool ready = gpio_get_level(cfg_.dout) == 0;
    if (ready) {
        uint32_t v = 0;
        // SCK high for more than 60 us powers the HX711 down, so the ~50 us clock-out
        // must not be interrupted.
        taskENTER_CRITICAL(&mux_);
        for (int i = 0; i < 24; ++i) {
            gpio_set_level(cfg_.sck, 1);
            esp_rom_delay_us(1);
            v = (v << 1) | static_cast<uint32_t>(gpio_get_level(cfg_.dout));
            gpio_set_level(cfg_.sck, 0);
            esp_rom_delay_us(1);
        }
        // 25th pulse: the next conversion is channel A, gain 128.
        gpio_set_level(cfg_.sck, 1);
        esp_rom_delay_us(1);
        gpio_set_level(cfg_.sck, 0);
        taskEXIT_CRITICAL(&mux_);

        if (v & 0x800000u) v |= 0xFF000000u;   // sign-extend 24 -> 32 bit
        out = static_cast<int32_t>(v);
    }
    gpio_intr_enable(cfg_.dout);
    return ready;
}

void Hx711::power_down() {
    gpio_set_level(cfg_.sck, 0);
    gpio_set_level(cfg_.sck, 1);
    esp_rom_delay_us(70);
}

void Hx711::power_up() { gpio_set_level(cfg_.sck, 0); }

}  // namespace hx711
