#pragma once
// 0.91" SSD1306 128x32 OLED on u8g2, over the ESP-IDF I2C master driver.
//
// Draw into the frame buffer with u8g2 calls (via u8g2()), then flush(). flush() only
// sends the frame when it differs from the last one sent, so an unchanged screen costs
// no bus traffic and no wakeups. One display per firmware (the u8g2 callbacks are global).

#include <cstdint>
#include "driver/gpio.h"
#include "esp_err.h"
#include "u8g2.h"

namespace display {

struct Config {
    gpio_num_t sda, scl;
    uint8_t    address;   // 7-bit, usually 0x3C
};

class Display {
public:
    esp_err_t init(const Config& cfg);
    u8g2_t* u8g2() { return &u8g2_; }
    void flush();
    void power_save(bool on);

private:
    u8g2_t  u8g2_{};
    uint8_t last_[512] = {};   // last frame sent (128x32 / 8)
    bool    sent_ = false;
};

}  // namespace display
