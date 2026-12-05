#pragma once
// Screen: two rows, one per belt: the belt letter and its tension, over a bar. A notch at
// the centre of each row marks the middle of the target range. The bar has three stages:
//   coarse  more than kFineBand from the middle: fills from the left, full width = 2x middle
//   fine    within kFineBand: grows from the centre notch, left = under, right = over;
//           half the width = kFineBand, so the last few percent spread over the screen
//   target  inside the target range: no bar, a frame around the row
// In calibration mode this board's row shows the force on the probe's nose in grams instead,
// with no bar and no notch.
// Text is drawn XOR, so it reads over the bar and over the empty part.

#include "display.hpp"
#include "esp_err.h"

namespace hx2::ui {

struct Reading {
    bool  online = false;
    bool  remote = false;   // from the other board: drawn with a lower-case letter
    bool  stable = false;   // not drawn (console only)
    float tension_n = 0.0f;
    bool  grams = false;    // calibration mode: show force_g (force on the probe's nose), no bar
    float force_g = 0.0f;
};

esp_err_t init(const display::Config& cfg);
void message(const char* line1, const char* line2 = nullptr);
void draw(const Reading& a, const Reading& b, float target_min_n, float target_max_n);

}  // namespace hx2::ui
