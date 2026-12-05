#include "app.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "config.hpp"
#include "driver/temperature_sensor.h"
#include "esp_log.h"
#include "events.hpp"
#include "output.hpp"
#include "probe.hpp"
#include "radio.h"
#include "sdkconfig.h"
#include "ui.hpp"

namespace hx2::app {

namespace {

const char* TAG = "app";

// Milliseconds to ticks, rounded up: pdMS_TO_TICKS rounds down, so a short wait would
// become 0 and turn the event loop into a busy spin.
TickType_t ticks_ceil(uint32_t ms) {
    return static_cast<TickType_t>((ms + portTICK_PERIOD_MS - 1) / portTICK_PERIOD_MS);
}

class App {
public:
    App(const settings::Data& data, bool loaded);
    void run();

private:
    // A tare or force calibration: averages the next kCaptureSamples raw samples.
    struct Capture {
        enum class Kind : uint8_t { None, Tare, CalForce } kind = Kind::None;
        float            known_n = 0.0f;
        bool             has_cmd = false;
        Command          cmd{};
        probe::Averager  avg;
        uint32_t         last_ms = 0;   // start, then last sample: for the timeout
    };

    struct Peer {
        bool     valid = false;
        char     belt = 0;
        bool     stable = false;
        float    tension_n = 0.0f;
        uint32_t ms = 0;
    };

    void handle(const Event& e, uint32_t now);
    void on_sample(int32_t raw, uint32_t ms);
    void on_command(const Command& c, uint32_t now);
    void complete(const Command& c, bool ok);

    bool covers_us(char which) const { return which == '*' || which == settings_.belt; }
    void tare_everywhere(char which, const Command* cmd, uint32_t now);
    bool start_capture(Capture::Kind kind, float known_n, const Command* cmd, uint32_t now);
    void finish_capture(bool ok);

    bool set_target(float min_n, float max_n, bool tell_peer);
    void set_hold(bool on, uint32_t now);

    ui::Reading resolve(char belt, uint32_t now) const;
    void render(uint32_t now);
    void publish_live(const ui::Reading& a, const ui::Reading& b);
    void format_status(char* buf, size_t len, uint32_t now) const;
    void refresh_status(uint32_t now);

    settings::Data settings_;
    probe::Probe   probe_{config::kProbe};
    Capture        cap_;
    Peer           peer_;
    bool           linked_ = false;
    bool           phone_ = false;
    bool           hold_ = false;
    bool           cal_mode_ = false;   // this board's row shows nose force in grams
    bool           streaming_ = false;
    bool           dirty_ = true;
    uint32_t       last_draw_ = 0;
    ui::Reading    held_a_, held_b_;
    temperature_sensor_handle_t tsens_ = nullptr;
};

App::App(const settings::Data& data, bool loaded) : settings_(data) {
    probe_.cal = data.cal;
    const temperature_sensor_config_t tc = TEMPERATURE_SENSOR_CONFIG_DEFAULT(-10, 80);
    if (temperature_sensor_install(&tc, &tsens_) != ESP_OK) tsens_ = nullptr;

    ESP_LOGI(TAG, "%s; this board measures belt %c", loaded ? "settings loaded" : "no settings, using defaults",
             settings_.belt);
    radio_set_belt(settings_.belt);
    refresh_status(now_ms());
    // Power-up tare, like a kitchen scale: whatever is on the probe at boot is zero.
    // If the HX711 doesn't answer, the saved offset stays.
    start_capture(Capture::Kind::Tare, 0.0f, nullptr, now_ms());
}

void App::run() {
    for (;;) {
        const uint32_t now = now_ms();
        TickType_t wait = ticks_ceil(config::kIdleTickMs);
        if (dirty_) {
            const uint32_t since = now - last_draw_;
            wait = since >= config::kDrawIntervalMs ? 0 : ticks_ceil(config::kDrawIntervalMs - since);
        }
        Event e;
        if (events::receive(e, wait)) {
            handle(e, now_ms());
        } else {
            dirty_ = true;   // idle tick: peer and probe timeouts change what is shown
        }

        const uint32_t t = now_ms();
        if (cap_.kind != Capture::Kind::None && t - cap_.last_ms > config::kCaptureTimeoutMs) {
            ESP_LOGW(TAG, "capture timed out: no samples from the HX711");
            finish_capture(false);
        }
        if (dirty_ && t - last_draw_ >= config::kDrawIntervalMs) render(t);
    }
}

void App::handle(const Event& e, uint32_t now) {
    dirty_ = true;
    switch (e.type) {
    case Event::Type::Sample:
        on_sample(e.sample.raw, e.sample.ms);
        break;
    case Event::Type::PeerReading:
        peer_ = {true, e.peer.belt, e.peer.stable, e.peer.tension_n, now};
        break;
    case Event::Type::PeerTare:
        if (covers_us(e.belt) && probe_.online(now)) start_capture(Capture::Kind::Tare, 0.0f, nullptr, now);
        break;
    case Event::Type::PeerTarget:
        set_target(e.target.min_n, e.target.max_n, false);
        break;
    case Event::Type::LinkState:
        linked_ = e.linked;
        ESP_LOGI(TAG, "link %s", linked_ ? "up" : "down");
        break;
    case Event::Type::AppState:
        phone_ = e.linked;
        ESP_LOGI(TAG, "phone %s", phone_ ? "connected" : "gone");
        break;
    case Event::Type::Command:
        on_command(e.command, now);
        break;
    }
}

void App::on_sample(int32_t raw, uint32_t ms) {
    probe_.add(raw, ms);
    if (cap_.kind != Capture::Kind::None) {
        cap_.last_ms = ms;
        if (cap_.avg.add(raw)) finish_capture(true);
    }
    radio_peer_publish(settings_.belt, probe_.tension_n(), probe_.stable(ms));

    if (streaming_) {
        const ui::Reading a = resolve('A', ms), b = resolve('B', ms);
        output::printf("%lu,%ld,%.3f,%.3f\n", static_cast<unsigned long>(ms), static_cast<long>(raw),
                    a.online ? a.tension_n : NAN, b.online ? b.tension_n : NAN);
    }
}

void App::on_command(const Command& c, uint32_t now) {
    switch (c.id) {
    case CommandId::SetBelt:
        settings_.belt = c.belt;
        radio_set_belt(c.belt);
        complete(c, true);
        break;
    case CommandId::Tare:
        tare_everywhere(c.belt, &c, now);
        break;
    case CommandId::CalForce:
        if (!probe_.online(now) || !start_capture(Capture::Kind::CalForce, c.value, &c, now)) complete(c, false);
        break;
    case CommandId::CalReset: {   // a reset sticks: saved at once, like the target
        probe::reset_calibration(probe_.cal);
        settings_.cal = probe_.cal;
        const bool saved = settings::save(settings_) == ESP_OK;
        ESP_LOGI(TAG, "calibration reset to defaults%s", saved ? " and saved" : ", SAVE FAILED");
        complete(c, saved);
        break;
    }
    case CommandId::CalTension: {
        const float measured_k1 = probe_.tension_n() / probe_.cal.k;
        complete(c, probe_.online(now) && probe::calibrate_tension(probe_.cal, measured_k1, c.value));
        break;
    }
    case CommandId::SetTarget:
        complete(c, set_target(c.value, c.value2, true));
        break;
    case CommandId::SetGeometry:
        complete(c, probe::set_geometry(probe_.cal, c.value, c.value2));
        break;
    case CommandId::Hold:
        set_hold(c.value < 0.0f ? !hold_ : c.value > 0.5f, now);
        complete(c, true);
        break;
    case CommandId::CalMode:
        cal_mode_ = c.value < 0.0f ? !cal_mode_ : c.value > 0.5f;
        ESP_LOGI(TAG, "calibration mode %s", cal_mode_ ? "on" : "off");
        complete(c, true);
        break;
    case CommandId::Status:
        complete(c, true);
        break;
    case CommandId::Show: {
        char text[RADIO_STATUS_MAX];
        format_status(text, sizeof text, now);
        output::text(text);
        complete(c, true);
        break;
    }
    case CommandId::Save:
        settings_.cal = probe_.cal;
        complete(c, settings::save(settings_) == ESP_OK);
        break;
    case CommandId::Load: {
        settings::Data d;
        const bool ok = settings::load(d);
        if (ok) {
            settings_ = d;
            probe_.cal = d.cal;
            radio_set_belt(d.belt);
        }
        complete(c, ok);
        break;
    }
    case CommandId::Stream:
        streaming_ = !streaming_;
        if (streaming_) output::printf("ms,raw,TA,TB\n");
        complete(c, true);
        break;
    }
}

// Every command ends here: the phone's status text is brought up to date before the answer
// goes out, so a phone that reads it after the answer sees the result.
void App::complete(const Command& c, bool ok) {
    refresh_status(now_ms());
    c.finish(ok);
}

// Tare here (if the request covers this board's belt) and ask the peer to do the same.
// Without a local tare, "ok" means the request for the peer's belt went out over the link.
void App::tare_everywhere(char which, const Command* cmd, uint32_t now) {
    radio_peer_request_tare(which);
    if (covers_us(which) && probe_.online(now)) {
        if (!start_capture(Capture::Kind::Tare, 0.0f, cmd, now) && cmd) complete(*cmd, false);
        return;
    }
    if (cmd) complete(*cmd, which != settings_.belt && linked_);
}

bool App::start_capture(Capture::Kind kind, float known_n, const Command* cmd, uint32_t now) {
    if (cap_.kind != Capture::Kind::None) return false;   // one at a time
    cap_.kind = kind;
    cap_.known_n = known_n;
    cap_.has_cmd = cmd != nullptr;
    if (cmd) cap_.cmd = *cmd;
    cap_.avg.start(config::kCaptureSamples);
    cap_.last_ms = now;
    return true;
}

void App::finish_capture(bool ok) {
    if (ok) {
        const int32_t mean = cap_.avg.mean();
        if (cap_.kind == Capture::Kind::Tare) {
            probe_.cal.offset = mean;
            probe_.clear();   // drop pre-tare samples so the reading drops to zero at once
            ESP_LOGI(TAG, "tared belt %c, offset %ld", settings_.belt, static_cast<long>(mean));
        } else {
            ok = probe::calibrate_force(probe_.cal, mean, cap_.known_n);
        }
    }
    cap_.avg.cancel();
    if (cap_.has_cmd) complete(cap_.cmd, ok);
    cap_ = Capture{};
    dirty_ = true;
}

// The target range is shared: set here or by the peer, applied and saved on both boards.
bool App::set_target(float min_n, float max_n, bool tell_peer) {
    if (!(min_n > 0.0f) || !(max_n >= min_n)) return false;
    settings_.target_min_n = min_n;
    settings_.target_max_n = max_n;
    if (tell_peer) radio_peer_send_target(min_n, max_n);
    settings_.cal = probe_.cal;
    const bool saved = settings::save(settings_) == ESP_OK;
    ESP_LOGI(TAG, "target %.1f..%.1f N%s", min_n, max_n, tell_peer ? "" : " (from peer)");
    return saved;
}

// Freeze what is shown now, to read after pulling the probe out.
void App::set_hold(bool on, uint32_t now) {
    if (on && !hold_) {
        held_a_ = resolve('A', now);
        held_b_ = resolve('B', now);
    }
    hold_ = on;
}

// Belt `belt` as shown: this board's probe, or the peer's latest reading.
ui::Reading App::resolve(char belt, uint32_t now) const {
    ui::Reading r;
    if (belt == settings_.belt) {
        r.online = probe_.online(now);
        r.stable = probe_.stable(now);
        r.tension_n = probe_.tension_n();
        r.grams = cal_mode_;
        r.force_g = probe_.force_n() / config::kGravity * 1000.0f;
    } else {
        r.remote = true;
        if (peer_.valid && peer_.belt == belt && now - peer_.ms <= config::kPeerTimeoutMs) {
            r.online = true;
            r.stable = peer_.stable;
            r.tension_n = peer_.tension_n;
        }
    }
    return r;
}

void App::render(uint32_t now) {
    last_draw_ = now;
    dirty_ = false;
    const ui::Reading a = hold_ ? held_a_ : resolve('A', now);
    const ui::Reading b = hold_ ? held_b_ : resolve('B', now);
    if (phone_) publish_live(a, b);
    switch (cap_.kind) {
    case Capture::Kind::Tare:     ui::message("tare..."); return;
    case Capture::Kind::CalForce: ui::message("cal...");  return;
    case Capture::Kind::None:     break;
    }
    ui::draw(a, b, settings_.target_min_n, settings_.target_max_n);
}

void App::publish_live(const ui::Reading& a, const ui::Reading& b) {
    const radio_live_t live = {
        .a_online = a.online,
        .b_online = b.online,
        .a_stable = a.stable,
        .b_stable = b.stable,
        .hold = hold_,
        .busy = cap_.kind != Capture::Kind::None,
        .cal_mode = cal_mode_,
        .a_n = a.grams ? a.force_g : a.tension_n,
        .b_n = b.grams ? b.force_g : b.tension_n,
        .target_min_n = settings_.target_min_n,
        .target_max_n = settings_.target_max_n,
    };
    radio_app_publish(&live);
}

// The `show` text, also the phone's status text.
void App::format_status(char* buf, size_t len, uint32_t now) const {
    size_t n = 0;
    auto put = [&](const char* fmt, auto... args) {
        if (n < len) n += std::snprintf(buf + n, len - n, fmt, args...);
    };

    const probe::Calibration& c = probe_.cal;
    put("%c (this board): offset=%ld cpn=%.2f s=%.2fmm d=%.3fmm k=%.4f | raw=%ld F=%.3fN T=%.2fN %s\n",
        settings_.belt, static_cast<long>(c.offset), c.counts_per_n, c.span_mm, c.defl_mm, c.k,
        static_cast<long>(probe_.raw_mean()), probe_.force_n(), probe_.tension_n(),
        probe_.online(now) ? (probe_.stable(now) ? "stable" : "settling") : "OFFLINE");

    put("target: %.1f..%.1f N (%.1f..%.1f lbf), fine zone +-%.0f%% of the middle\n", settings_.target_min_n,
        settings_.target_max_n, settings_.target_min_n / config::kLbf, settings_.target_max_n / config::kLbf,
        config::kFineBand * 100.0f);

    const char other = settings_.belt == 'A' ? 'B' : 'A';
    const ui::Reading p = resolve(other, now);
    if (p.online) {
        put("%c (peer): T=%.2fN %s\n", other, p.tension_n, p.stable ? "stable" : "settling");
    } else {
        put("%c (peer): no data\n", other);
    }

    char addr[18];
    radio_address(addr, sizeof addr);
    const radio_stats_t s = radio_stats();
    put("link: %s, group %d, BLE %s | adverts %lu, hx2 seen %lu, connects %lu, failures %lu, phone %s (%lu)\n",
        linked_ ? "linked" : "no peer", CONFIG_HX2_LINK_GROUP, addr, static_cast<unsigned long>(s.adverts_seen),
        static_cast<unsigned long>(s.peers_seen), static_cast<unsigned long>(s.connects),
        static_cast<unsigned long>(s.failures), phone_ ? "connected" : "none",
        static_cast<unsigned long>(s.app_connects));

    float celsius = NAN;
    if (tsens_ && temperature_sensor_enable(tsens_) == ESP_OK) {
        temperature_sensor_get_celsius(tsens_, &celsius);
        temperature_sensor_disable(tsens_);
    }
    put("chip: %.1f C, CPU %d..%d MHz, light sleep on | console bytes dropped %lu\n", celsius, config::kCpuMinMhz,
        config::kCpuMaxMhz, static_cast<unsigned long>(output::dropped_bytes()));
}

void App::refresh_status(uint32_t now) {
    char text[RADIO_STATUS_MAX];
    format_status(text, sizeof text, now);
    radio_app_set_status(text);
}

App* instance;

void task(void*) {
    instance->run();
}

}  // namespace

esp_err_t start(const settings::Data& data, bool loaded) {
    instance = new App(data, loaded);
    if (xTaskCreatePinnedToCore(task, "app", config::kAppTaskStack, nullptr, config::kAppTaskPrio, nullptr,
                                config::kAppCore) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

}  // namespace hx2::app
