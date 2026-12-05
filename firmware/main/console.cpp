#include "console.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "config.hpp"
#include "esp_check.h"
#include "esp_console.h"
#include "esp_pm.h"
#include "events.hpp"
#include "output.hpp"

namespace hx2::console {

namespace {

const char* TAG = "console";
constexpr TickType_t kReplyTimeout = pdMS_TO_TICKS(5000);   // captures take ~2 s

// The app's answer: wakes the console task, which waits for it in run().
void reply(uintptr_t token, bool ok) {
    xTaskNotify(reinterpret_cast<TaskHandle_t>(token), ok ? 1 : 2, eSetValueWithOverwrite);
}

// Post a command to the app and wait for its answer. quiet: print nothing on success.
int run(Command c, bool quiet = false) {
    c.reply = reply;
    c.token = reinterpret_cast<uintptr_t>(xTaskGetCurrentTaskHandle());
    xTaskNotifyStateClear(nullptr);
    Event e{.type = Event::Type::Command, .command = c};
    uint32_t result = 0;
    const bool ok = events::post(e, pdMS_TO_TICKS(100)) &&
                    xTaskNotifyWait(0, UINT32_MAX, &result, kReplyTimeout) == pdTRUE && result == 1;
    if (!ok || !quiet) output::printf("%s\n", ok ? "ok" : "FAILED");
    return ok ? 0 : 1;
}

int usage(const char* text) {
    output::printf("usage: %s\n", text);
    return 1;
}

// "a" / "b" -> 'A' / 'B', else 0
char belt_arg(const char* s) {
    if (!s[0] || s[1]) return 0;
    const char c = static_cast<char>(s[0] & ~0x20);
    return c == 'A' || c == 'B' ? c : 0;
}

bool float_arg(const char* s, float& out) {
    char* end;
    out = std::strtof(s, &end);
    return end != s && *end == 0;
}

Command cmd(CommandId id) {
    return Command{.id = id, .belt = 0, .value = 0, .value2 = 0, .reply = nullptr, .token = 0};
}

int cmd_chan(int argc, char** argv) {
    Command c = cmd(CommandId::SetBelt);
    if (argc != 2 || !(c.belt = belt_arg(argv[1]))) return usage("chan <a|b>");
    return run(c);
}

int cmd_tare(int argc, char** argv) {
    Command c = cmd(CommandId::Tare);
    c.belt = argc == 2 ? belt_arg(argv[1]) : '*';
    if (argc > 2 || !c.belt) return usage("tare [a|b]");
    return run(c);
}

// cal <grams> | cal reset
int cmd_cal(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "reset") == 0) return run(cmd(CommandId::CalReset));
    Command c = cmd(CommandId::CalForce);
    float grams;
    if (argc != 2 || !float_arg(argv[1], grams) || grams <= 0) return usage("cal <grams> | cal reset");
    c.value = grams / 1000.0f * config::kGravity;
    return run(c);
}

int cmd_rig(int argc, char** argv) {
    Command c = cmd(CommandId::CalTension);
    if (argc != 2 || !float_arg(argv[1], c.value) || c.value <= 0) return usage("rig <newtons>");
    return run(c);
}

int cmd_fix(int argc, char** argv) {
    Command c = cmd(CommandId::SetGeometry);
    if (argc != 3 || !float_arg(argv[1], c.value) || !float_arg(argv[2], c.value2)) {
        return usage("fix <span_mm> <deflection_mm>");
    }
    return run(c);
}

// target 9mm | target <min> <max> | target <N> (+-3 %). Sets and saves both boards.
int cmd_target(int argc, char** argv) {
    Command c = cmd(CommandId::SetTarget);
    bool ok = false;
    if (argc == 2) {
        for (const config::TargetPreset& p : config::kTargetPresets) {
            if (std::strcmp(argv[1], p.name) == 0) {
                c.value = p.min_n;
                c.value2 = p.max_n;
                ok = true;
            }
        }
        float n;
        if (!ok && float_arg(argv[1], n) && n > 0) {
            c.value = n * (1.0f - config::kSingleTargetBand);
            c.value2 = n * (1.0f + config::kSingleTargetBand);
            ok = true;
        }
    } else if (argc == 3) {
        ok = float_arg(argv[1], c.value) && float_arg(argv[2], c.value2) && c.value > 0 && c.value2 >= c.value;
    }
    if (!ok) return usage("target 6mm | 9mm | <newtons> | <min_N> <max_N>");
    return run(c);
}

// hold | hold on | hold off
int cmd_hold(int argc, char** argv) {
    Command c = cmd(CommandId::Hold);
    c.value = -1.0f;
    if (argc == 2 && std::strcmp(argv[1], "on") == 0) {
        c.value = 1.0f;
    } else if (argc == 2 && std::strcmp(argv[1], "off") == 0) {
        c.value = 0.0f;
    } else if (argc != 1) {
        return usage("hold [on|off]");
    }
    return run(c);
}

// calmode | calmode on | calmode off
int cmd_calmode(int argc, char** argv) {
    Command c = cmd(CommandId::CalMode);
    c.value = -1.0f;
    if (argc == 2 && std::strcmp(argv[1], "on") == 0) {
        c.value = 1.0f;
    } else if (argc == 2 && std::strcmp(argv[1], "off") == 0) {
        c.value = 0.0f;
    } else if (argc != 1) {
        return usage("calmode [on|off]");
    }
    return run(c);
}

int cmd_show(int, char**)   { return run(cmd(CommandId::Show), true); }
int cmd_save(int, char**)   { return run(cmd(CommandId::Save)); }
int cmd_load(int, char**)   { return run(cmd(CommandId::Load)); }
int cmd_stream(int, char**) { return run(cmd(CommandId::Stream), true); }

// Read-only global state: printed straight from the console task.
int cmd_pm(int, char**) {
    esp_pm_dump_locks(stdout);
    std::fflush(stdout);
    return 0;
}

struct Entry {
    const char* name;
    const char* hint;
    const char* help;
    esp_console_cmd_func_t func;
};

constexpr Entry kCommands[] = {
    {"chan", "<a|b>", "Which belt this board's probe measures (then 'save')", cmd_chan},
    {"tare", "[a|b]", "Zero both belts, or one, here and on the peer (probes unloaded)", cmd_tare},
    {"cal", "<grams>|reset", "Known mass resting on this probe's nose -> counts/N; reset: back to defaults, saved", cmd_cal},
    {"rig", "<newtons>", "This probe on a belt of known tension -> correction k", cmd_rig},
    {"fix", "<span_mm> <deflection_mm>", "Set this probe's fixture geometry", cmd_fix},
    {"target", "6mm|9mm|<N>|<min> <max>", "Target tension range; sets and saves both boards", cmd_target},
    {"hold", "[on|off]", "Freeze the display (toggle without an argument)", cmd_hold},
    {"calmode", "[on|off]", "This probe's row shows nose force in grams (toggle without an argument)", cmd_calmode},
    {"show", nullptr, "Calibration, live values, link and chip state", cmd_show},
    {"save", nullptr, "Store belt and calibration in flash", cmd_save},
    {"load", nullptr, "Reload belt and calibration from flash", cmd_load},
    {"stream", nullptr, "Toggle CSV output: ms,raw,TA,TB", cmd_stream},
    {"pm", nullptr, "Power-management locks: who keeps the chip from light sleep", cmd_pm},
};

esp_err_t setup() {
    esp_console_repl_t* repl = nullptr;
    esp_console_repl_config_t cfg = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    cfg.prompt = "hx2> ";
    cfg.max_cmdline_length = 64;
    cfg.task_core_id = config::kAppCore;
    ESP_RETURN_ON_ERROR(esp_console_new_repl_stdio(&cfg, &repl), TAG, "repl");

    ESP_RETURN_ON_ERROR(esp_console_register_help_command(), TAG, "help");
    for (const Entry& e : kCommands) {
        esp_console_cmd_t c{};
        c.command = e.name;
        c.hint = e.hint;
        c.help = e.help;
        c.func = e.func;
        ESP_RETURN_ON_ERROR(esp_console_cmd_register(&c), TAG, "register %s", e.name);
    }
    return esp_console_start_repl(repl);
}

}  // namespace

// Call from a task on config::kAppCore: the console driver's interrupt is allocated on the
// calling core (see config.hpp).
esp_err_t start() {
    return setup();
}

}  // namespace hx2::console
