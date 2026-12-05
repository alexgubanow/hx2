#pragma once
// Monochrome OLED on u8g2, over the ESP-IDF I2C or SPI master driver.
//
// Draw into the frame buffer with u8g2 calls (via u8g2()), then flush(). flush() only
// sends the frame when it differs from the last one sent, so an unchanged screen costs
// no bus traffic and no wakeups. One display per firmware (the u8g2 callbacks are global).

#include <cstdint>
#include "driver/gpio.h"
#include "esp_err.h"
#include "u8g2.h"

namespace display {

enum class Model {
    Ssd1306_128x32_I2c,   // 0.91"
    Ssd1306_128x64_I2c,   // 0.96"
    Sh1106_128x64_Spi,    // 1.3", 4-wire SPI, CS tied to GND
};

struct Config {
    Model model;
    struct {
        gpio_num_t sda, scl;
        uint8_t address;    // 7-bit, usually 0x3C
    } i2c;
    struct {
        gpio_num_t mosi, sck, dc, rst;
    } spi;
};

class Display {
public:
    esp_err_t init(const Config& cfg);
    u8g2_t* u8g2() { return &u8g2_; }
    void flush();
    void power_save(bool on);

private:
    u8g2_t  u8g2_{};
    uint8_t last_[1024] = {};   // last frame sent (128x64 / 8)
    bool    sent_ = false;
};

}  // namespace display
