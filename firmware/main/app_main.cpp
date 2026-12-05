// HX2: two-board CoreXY belt tension meter.
//
// One HX711 probe per board. Each board measures one belt (A or B, a saved setting); the
// two boards link over BLE and both show A and B. A phone (Web Bluetooth page) connects to
// either board for live readings and control.
//
// Tasks: sensor (HX711 data-ready), app (all state, UI), console (REPL), plus the NimBLE
// host and the IDF timer tasks. Everything blocks between events, and power management
// light-sleeps the chip whenever nothing is pending.

#include "app.hpp"
#include "config.hpp"
#include "driver/gpio.h"
#include "console.hpp"
#include "esp_log.h"
#include "events.hpp"
#include "output.hpp"
#include "power.hpp"
#include "radio.h"
#include "sdkconfig.h"
#include "sensor.hpp"
#include "settings.hpp"
#include "ui.hpp"

namespace {

const char* TAG = "hx2";

constexpr display::Config kDisplay = {
    .sda = static_cast<gpio_num_t>(CONFIG_HX2_PIN_I2C_SDA),
    .scl = static_cast<gpio_num_t>(CONFIG_HX2_PIN_I2C_SCL),
    .address = 0x3C,
};

bool post(const hx2::Event& e) { return hx2::events::post(e); }

// A phone command becomes an app command; the app's answer goes back to the phone.
bool post_app_command(const radio_app_cmd_t* in, void*) {
    using hx2::CommandId;
    CommandId id;
    switch (in->op) {
    case RADIO_APP_OP_TARE:         id = CommandId::Tare; break;
    case RADIO_APP_OP_HOLD:         id = CommandId::Hold; break;
    case RADIO_APP_OP_SET_TARGET:   id = CommandId::SetTarget; break;
    case RADIO_APP_OP_SET_BELT:     id = CommandId::SetBelt; break;
    case RADIO_APP_OP_CAL_FORCE:    id = CommandId::CalForce; break;
    case RADIO_APP_OP_CAL_TENSION:  id = CommandId::CalTension; break;
    case RADIO_APP_OP_SET_GEOMETRY: id = CommandId::SetGeometry; break;
    case RADIO_APP_OP_SAVE:         id = CommandId::Save; break;
    case RADIO_APP_OP_STATUS:       id = CommandId::Status; break;
    case RADIO_APP_OP_CAL_MODE:     id = CommandId::CalMode; break;
    case RADIO_APP_OP_CAL_RESET:    id = CommandId::CalReset; break;
    default:                        return false;
    }
    const hx2::Command c = {
        .id = id,
        .belt = in->belt,
        .value = in->value,
        .value2 = in->value2,
        .reply = [](uintptr_t token, bool ok) { radio_app_reply(static_cast<uint32_t>(token), ok); },
        .token = in->token,
    };
    return post(hx2::Event{.type = hx2::Event::Type::Command, .command = c});
}

struct StartArgs {
    TaskHandle_t        done;
    settings::Data      data;
    bool                loaded;
};

// Display, GPIO interrupts, app task and console. Runs on config::kAppCore, so the drivers'
// interrupts are allocated there and CPU0 is left to BLE (see config.hpp).
void start_app_core(void* arg) {
    using namespace hx2;
    const StartArgs& start = *static_cast<const StartArgs*>(arg);

    if (ui::init(kDisplay) == ESP_OK) {
        ui::message("HX2", "zeroing...");
    } else {
        ESP_LOGE(TAG, "display init failed, running without it");
    }

    ESP_ERROR_CHECK(app::start(start.data, start.loaded));
    ESP_ERROR_CHECK(gpio_install_isr_service(0));   // per-pin GPIO interrupts (HX711 data ready)
    ESP_ERROR_CHECK(sensor::start());
    ESP_ERROR_CHECK(console::start());

    xTaskNotifyGive(start.done);
    vTaskDelete(nullptr);
}

}  // namespace

extern "C" void app_main() {
    using namespace hx2;

    output::init();
    ESP_ERROR_CHECK(power::init({.max_cpu_mhz = config::kCpuMaxMhz, .min_cpu_mhz = config::kCpuMinMhz}));
    ESP_ERROR_CHECK(settings::init());
    events::init();

    StartArgs start = {.done = xTaskGetCurrentTaskHandle(), .data = {}, .loaded = false};
    start.loaded = settings::load(start.data);

    // BLE on CPU0, where app_main runs.
    const radio_config_t radio = {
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
        .on_app_command = post_app_command,
        .on_app_state = [](bool connected, void*) { post(Event{.type = Event::Type::AppState, .linked = connected}); },
        .ctx = nullptr,
    };
    if (radio_init(&radio, start.data.belt) != ESP_OK) ESP_LOGE(TAG, "BLE failed to start, running stand-alone");

    // Everything else on CPU1. Events posted meanwhile wait in the queue for the app task.
    xTaskCreatePinnedToCore(start_app_core, "start", 4096, &start, 5, nullptr, config::kAppCore);
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
}
