#include "button.hpp"

#include "config.hpp"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_timer.h"
#include "events.hpp"
#include "freertos/timers.h"
#include "sdkconfig.h"

namespace hx2::button {

static constexpr gpio_num_t kPin = static_cast<gpio_num_t>(CONFIG_HX2_PIN_BUTTON);
static const char* TAG = "button";

static esp_timer_handle_t poll_timer;
static uint32_t down_ms;          // time of the first poll that saw the button down
static bool     long_fired;

static void post(Event::Type t) {
    events::post(Event{.type = t, .belt = 0});
}

static void start_polling(void*, uint32_t) {   // timer service task
    down_ms = now_ms();
    long_fired = false;
    esp_timer_start_periodic(poll_timer, config::kButtonPollMs * 1000);
}

static void IRAM_ATTR on_press(void*) {
    gpio_intr_disable(kPin);
    BaseType_t woken = pdFALSE;
    xTimerPendFunctionCallFromISR(start_polling, nullptr, 0, &woken);
    portYIELD_FROM_ISR(woken);
}

static void poll(void*) {   // esp_timer task
    const uint32_t held = now_ms() - down_ms;
    if (gpio_get_level(kPin) == 0) {
        if (!long_fired && held >= config::kLongPressMs) {
            long_fired = true;
            post(Event::Type::ButtonLong);
        }
        return;
    }
    esp_timer_stop(poll_timer);
    if (!long_fired && held >= config::kDebounceMs) post(Event::Type::ButtonShort);
    gpio_intr_enable(kPin);
}

esp_err_t start() {
    const gpio_config_t io = {
        .pin_bit_mask = 1ULL << kPin,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_LOW_LEVEL,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&io), TAG, "gpio");

    const esp_timer_create_args_t args = {
        .callback = poll,
        .arg = nullptr,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "button",
        .skip_unhandled_events = true,
    };
    ESP_RETURN_ON_ERROR(esp_timer_create(&args, &poll_timer), TAG, "timer");

    ESP_RETURN_ON_ERROR(gpio_isr_handler_add(kPin, on_press, nullptr), TAG, "isr");
    return gpio_wakeup_enable(kPin, GPIO_INTR_LOW_LEVEL);
}

}  // namespace hx2::button
