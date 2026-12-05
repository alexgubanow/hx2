#pragma once
// Non-blocking text output to the console.
//
// USB-Serial-JTAG writes block (up to 50 ms per write, holding the stdout lock) whenever
// no terminal is reading the port. So no working task writes to it directly: ESP_LOG and
// hx2::output::printf() copy text into a RAM ring buffer and return at once, and a
// low-priority task drains the buffer to stdout. When the buffer is full, text is dropped
// (and counted) rather than stalling the caller.

#include <cstdint>

namespace hx2::output {

void init();   // call first in app_main: also redirects ESP_LOG

[[gnu::format(printf, 1, 2)]] void printf(const char* fmt, ...);   // up to 255 bytes
void text(const char* s);                                           // any length

uint32_t dropped_bytes();

}  // namespace hx2::output
