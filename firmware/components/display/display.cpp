#include "display.hpp"

#include <cstring>

#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace display {
namespace {

constexpr const char* TAG = "display";
constexpr uint32_t kI2cHz = 400'000;
constexpr int kI2cTimeoutMs = 50;

// u8g2's callbacks carry no user pointer, so the bus state is file-global (one display).
struct Bus {
    Config cfg{};
    i2c_master_bus_handle_t i2c_bus = nullptr;
    i2c_master_dev_handle_t i2c_dev = nullptr;
    uint8_t buf[256];   // one u8g2 I2C transfer (u8g2 sends at most ~32 bytes at a time)
    size_t  len = 0;
};
Bus bus;

uint8_t i2c_byte_cb(u8x8_t*, uint8_t msg, uint8_t arg_int, void* arg_ptr) {
    switch (msg) {
    case U8X8_MSG_BYTE_START_TRANSFER:
        bus.len = 0;
        break;
    case U8X8_MSG_BYTE_SEND:
        if (bus.len + arg_int > sizeof bus.buf) return 0;
        std::memcpy(bus.buf + bus.len, arg_ptr, arg_int);
        bus.len += arg_int;
        break;
    case U8X8_MSG_BYTE_END_TRANSFER:
        return i2c_master_transmit(bus.i2c_dev, bus.buf, bus.len, kI2cTimeoutMs) == ESP_OK;
    default:   // INIT (bus is set up in Display::init), SET_DC (not used on I2C)
        break;
    }
    return 1;
}

uint8_t gpio_delay_cb(u8x8_t*, uint8_t msg, uint8_t arg_int, void*) {
    switch (msg) {
    case U8X8_MSG_DELAY_MILLI:
        vTaskDelay(pdMS_TO_TICKS(arg_int) ? pdMS_TO_TICKS(arg_int) : 1);
        break;
    case U8X8_MSG_DELAY_10MICRO:
        esp_rom_delay_us(10u * arg_int);
        break;
    case U8X8_MSG_DELAY_100NANO:
        esp_rom_delay_us(1);
        break;
    default:   // GPIO_AND_DELAY_INIT and pins we don't drive (no reset line on the module)
        break;
    }
    return 1;
}

esp_err_t init_i2c(const Config& cfg) {
    i2c_master_bus_config_t bc = {};
    bc.i2c_port = -1;
    bc.sda_io_num = cfg.sda;
    bc.scl_io_num = cfg.scl;
    bc.clk_source = I2C_CLK_SRC_DEFAULT;
    bc.glitch_ignore_cnt = 7;
    bc.flags.enable_internal_pullup = 1;   // modules have their own; this only helps
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bc, &bus.i2c_bus), TAG, "I2C bus");

    i2c_device_config_t dc = {};
    dc.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dc.device_address = cfg.address;
    dc.scl_speed_hz = kI2cHz;
    return i2c_master_bus_add_device(bus.i2c_bus, &dc, &bus.i2c_dev);
}

}  // namespace

esp_err_t Display::init(const Config& cfg) {
    bus.cfg = cfg;
    ESP_RETURN_ON_ERROR(init_i2c(cfg), TAG, "I2C");
    u8g2_Setup_ssd1306_i2c_128x32_univision_f(&u8g2_, U8G2_R0, i2c_byte_cb, gpio_delay_cb);
    u8g2_InitDisplay(&u8g2_);
    u8g2_SetPowerSave(&u8g2_, 0);
    u8g2_ClearBuffer(&u8g2_);
    sent_ = false;
    return ESP_OK;
}

void Display::flush() {
    const uint8_t* fb = u8g2_GetBufferPtr(&u8g2_);
    const size_t n = static_cast<size_t>(u8g2_GetBufferTileWidth(&u8g2_)) * u8g2_GetBufferTileHeight(&u8g2_) * 8;
    if (sent_ && std::memcmp(fb, last_, n) == 0) return;
    u8g2_SendBuffer(&u8g2_);
    std::memcpy(last_, fb, n);
    sent_ = true;
}

void Display::power_save(bool on) { u8g2_SetPowerSave(&u8g2_, on ? 1 : 0); }

}  // namespace display
