#include "output.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "config.hpp"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/ringbuf.h"
#include "freertos/task.h"

namespace hx2::output {

namespace {

constexpr size_t kBufferBytes = 4096;
constexpr size_t kLineMax = 256;

RingbufHandle_t ring;
volatile uint32_t dropped;

void send(const char* data, size_t n) {
    if (xRingbufferSend(ring, data, n, 0) != pdTRUE) dropped += n;
}

int write(const char* fmt, va_list args) {
    char line[kLineMax];
    int n = std::vsnprintf(line, sizeof line, fmt, args);
    if (n <= 0) return n;
    if (n >= static_cast<int>(sizeof line)) n = sizeof line - 1;   // truncated
    send(line, n);
    return n;
}

int log_vprintf(const char* fmt, va_list args) {
    return write(fmt, args);
}

void drain_task(void*) {
    for (;;) {
        size_t len = 0;
        void* data = xRingbufferReceiveUpTo(ring, &len, portMAX_DELAY, kLineMax);
        if (!data) continue;
        std::fwrite(data, 1, len, stdout);
        vRingbufferReturnItem(ring, data);
        if (xRingbufferGetCurFreeSize(ring) == xRingbufferGetMaxItemSize(ring)) std::fflush(stdout);
    }
}

}  // namespace

void init() {
    ring = xRingbufferCreate(kBufferBytes, RINGBUF_TYPE_BYTEBUF);
    configASSERT(ring);
    xTaskCreate(drain_task, "output", 3072, nullptr, config::kOutputTaskPrio, nullptr);
    esp_log_set_vprintf(log_vprintf);
}

void printf(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    write(fmt, args);
    va_end(args);
}

void text(const char* s) {
    const size_t n = std::strlen(s);
    if (n) send(s, n);
}

uint32_t dropped_bytes() { return dropped; }

}  // namespace hx2::output
