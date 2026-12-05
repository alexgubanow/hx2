// HX2: two-board CoreXY belt tension meter.
//
// One HX711 probe per board. Each board measures one belt (A or B, a saved setting); the
// two boards link over BLE and both show A, B and their difference.
//
// Tasks: sensor (HX711 data-ready), app (all state, UI), console (REPL), plus the NimBLE
// host and the IDF timer tasks. Everything blocks between events, and power management
// light-sleeps the chip whenever nothing is pending.

#include "app.hpp"
#include "button.hpp"
#include "config.hpp"
#include "driver/gpio.h"
#include "console.hpp"
#include "esp_log.h"
#include "events.hpp"
#include "output.hpp"
#include "peerlink.h"
#include "power.hpp"
#include "sdkconfig.h"
#include "sensor.hpp"
#include "settings.hpp"
#include "ui.hpp"

namespace {

const char* TAG = "hx2";

display::Config display_config() {
    display::Config c{};
#if CONFIG_HX2_DISPLAY_SSD1306_128X32_I2C
    c.model = display::Model::Ssd1306_128x32_I2c;
#elif CONFIG_HX2_DISPLAY_SSD1306_128X64_I2C
    c.model = display::Model::Ssd1306_128x64_I2c;
#elif CONFIG_HX2_DISPLAY_SH1106_128X64_SPI
    c.model = display::Model::Sh1106_128x64_Spi;
#endif
    c.i2c = {static_cast<gpio_num_t>(CONFIG_HX2_PIN_I2C_SDA), static_cast<gpio_num_t>(CONFIG_HX2_PIN_I2C_SCL), 0x3C};
    c.spi = {static_cast<gpio_num_t>(CONFIG_HX2_PIN_SPI_MOSI), static_cast<gpio_num_t>(CONFIG_HX2_PIN_SPI_SCK),
             static_cast<gpio_num_t>(CONFIG_HX2_PIN_SPI_DC), static_cast<gpio_num_t>(CONFIG_HX2_PIN_SPI_RST)};
    return c;
}

void post(const hx2::Event& e) { hx2::events::post(e); }

// Display, GPIO interrupts, app task and console. Runs on config::kAppCore, so the drivers'
// interrupts are allocated there and CPU0 is left to BLE (see config.hpp).
void start_app_core(void* done) {
    using namespace hx2;

    if (ui::init(display_config()) == ESP_OK) {
        ui::message("HX2", "zeroing...");
    } else {
        ESP_LOGE(TAG, "display init failed, running without it");
    }

    settings::Data data;
    const bool loaded = settings::load(data);
    ESP_ERROR_CHECK(app::start(data, loaded));
    ESP_ERROR_CHECK(gpio_install_isr_service(0));   // shared by the sensor and the button
    ESP_ERROR_CHECK(sensor::start());
    ESP_ERROR_CHECK(button::start());
    ESP_ERROR_CHECK(console::start());

    xTaskNotifyGive(static_cast<TaskHandle_t>(done));
    vTaskDelete(nullptr);
}

}  // namespace

extern "C" void app_main() {
    using namespace hx2;

    output::init();
    ESP_ERROR_CHECK(power::init({.max_cpu_mhz = config::kCpuMaxMhz, .min_cpu_mhz = config::kCpuMinMhz}));
    ESP_ERROR_CHECK(settings::init());
    events::init();

    // BLE on CPU0, where app_main runs.
    const peerlink_config_t link = {
        .group = CONFIG_HX2_LINK_GROUP,
        .on_peer_reading =
            [](char belt, float t, bool stable, void*) {
                post(Event{.type = Event::Type::PeerReading, .peer = {belt, stable, t}});
            },
        .on_peer_tare = [](char belt, void*) { post(Event{.type = Event::Type::PeerTare, .belt = belt}); },
        .on_peer_target =
            [](float min_n, float max_n, void*) {
                post(Event{.type = Event::Type::PeerTarget, .target = {min_n, max_n}});
            },
        .on_link_state = [](bool linked, void*) { post(Event{.type = Event::Type::LinkState, .linked = linked}); },
        .ctx = nullptr,
    };
    if (peerlink_init(&link) != ESP_OK) ESP_LOGE(TAG, "BLE link failed to start, running stand-alone");

    // Everything else on CPU1. Events posted meanwhile wait in the queue for the app task.
    xTaskCreatePinnedToCore(start_app_core, "start", 4096, xTaskGetCurrentTaskHandle(), 5, nullptr, config::kAppCore);
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
}
