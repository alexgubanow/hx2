#pragma once
// Screen layout: belt A, belt B, a rule, then the difference A - B (absolute and %).
// The same layout on 128x64 (profont17, 14 columns) and 128x32 (6x10, 21 columns).

#include "display.hpp"
#include "esp_err.h"

namespace hx2::ui {

struct Reading {
    bool  online = false;
    bool  remote = false;   // from the other board: drawn with a lower-case label
    bool  stable = false;
    float tension_n = 0.0f;
};

esp_err_t init(const display::Config& cfg);
void message(const char* line1, const char* line2 = nullptr);
void draw(const Reading& a, const Reading& b, bool hold);

}  // namespace hx2::ui
