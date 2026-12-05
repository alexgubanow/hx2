#include "events.hpp"

#include <atomic>

#include "config.hpp"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/queue.h"

namespace hx2 {

static const char* TAG = "events";
static QueueHandle_t queue;

void Command::finish(bool ok) const {
    if (reply_to) xTaskNotify(reply_to, ok ? 1 : 2, eSetValueWithOverwrite);
}

namespace events {

void init() {
    queue = xQueueCreate(config::kEventQueueLen, sizeof(Event));
    configASSERT(queue);
}

// Dropped events are counted and reported at most once a second, so a stalled app task
// can't also flood the log.
bool post(const Event& e, TickType_t wait) {
    static std::atomic<uint32_t> dropped{0};
    static std::atomic<uint32_t> last_report_ms{0};
    if (xQueueSend(queue, &e, wait) == pdTRUE) return true;
    const uint32_t n = ++dropped;
    const uint32_t now = now_ms();
    uint32_t last = last_report_ms.load();
    if (now - last >= 1000 && last_report_ms.compare_exchange_strong(last, now)) {
        ESP_LOGW(TAG, "queue full: %lu events dropped so far", static_cast<unsigned long>(n));
    }
    return false;
}

bool receive(Event& e, TickType_t wait) {
    return xQueueReceive(queue, &e, wait) == pdTRUE;
}

}  // namespace events

uint32_t now_ms() {
    return static_cast<uint32_t>(esp_timer_get_time() / 1000);
}

}  // namespace hx2
