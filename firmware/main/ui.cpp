#include "ui.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

#include "config.hpp"

namespace hx2::ui {

namespace {

constexpr int kMargin = 4;   // px, text inset from the left and right edges
constexpr int kRowGap = 2;   // px between the two rows, so two full bars don't merge

display::Display oled;

u8g2_t* g() { return oled.u8g2(); }

void bar(const Reading& r, float min_n, float max_n, int top, int height) {
    const float target_n = 0.5f * (min_n + max_n);
    if (!r.online || !(target_n > 0.0f)) return;
    const int width = u8g2_GetDisplayWidth(g());
    const int centre = width / 2;
    const float err = (r.tension_n - target_n) / target_n;   // fraction of the middle

    u8g2_SetDrawColor(g(), 1);
    if (r.tension_n >= min_n && r.tension_n <= max_n) {
        u8g2_DrawFrame(g(), 0, top, width, height);
    } else if (std::fabs(err) <= config::kFineBand) {
        const int dx = static_cast<int>(std::lround(err / config::kFineBand * centre));
        if (dx > 0) u8g2_DrawBox(g(), centre, top, dx, height);
        if (dx < 0) u8g2_DrawBox(g(), centre + dx, top, -dx, height);
    } else {
        const float frac = std::clamp(r.tension_n / (2.0f * target_n), 0.0f, 1.0f);
        const int fill = static_cast<int>(std::lround(frac * width));
        if (fill > 0) u8g2_DrawBox(g(), 0, top, fill, height);
    }
}

// Target mark: 2 px wide ticks at the top and bottom edge, clear of the text.
void notch(int top, int height) {
    const int centre = u8g2_GetDisplayWidth(g()) / 2;
    const int len = std::max(2, (height - u8g2_GetAscent(g())) / 2 - 1);
    u8g2_SetDrawColor(g(), 2);
    u8g2_DrawBox(g(), centre - 1, top, 2, len);
    u8g2_DrawBox(g(), centre - 1, top + height - len, 2, len);
}

void row(char letter, const Reading& r, float min_n, float max_n, int top, int height) {
    const int width = u8g2_GetDisplayWidth(g());
    if (!r.grams) {
        bar(r, min_n, max_n, top, height);
        notch(top, height);
    }

    // XOR: the text shows dark over the bar and light over the empty part.
    u8g2_SetDrawColor(g(), 2);
    const int baseline = top + (height + u8g2_GetAscent(g())) / 2;

    const char name[2] = {r.remote ? static_cast<char>(std::tolower(letter)) : letter, 0};
    u8g2_DrawStr(g(), kMargin, baseline, name);

    char value[12];
    if (r.online && r.grams) {
        const float g = std::fabs(r.force_g) < 0.05f ? 0.0f : r.force_g;   // no "-0.0"
        std::snprintf(value, sizeof value, "%.1fg", g);
    } else if (r.online) {
        const float t = std::fabs(r.tension_n) < 0.05f ? 0.0f : r.tension_n;
        std::snprintf(value, sizeof value, "%.1f", t);
    } else {
        std::snprintf(value, sizeof value, "--");
    }
    u8g2_DrawStr(g(), width - kMargin - u8g2_GetStrWidth(g(), value), baseline, value);
    u8g2_SetDrawColor(g(), 1);
}

}  // namespace

esp_err_t init(const display::Config& cfg) {
    const esp_err_t err = oled.init(cfg);
    if (err != ESP_OK) return err;
    u8g2_SetFont(g(), u8g2_font_profont17_mr);   // monospace: the digits don't shift as the value changes
    u8g2_SetFontMode(g(), 1);   // transparent, needed for XOR text
    return ESP_OK;
}

void message(const char* line1, const char* line2) {
    const int h = u8g2_GetDisplayHeight(g());
    const int row_h = (h - kRowGap) / 2;
    u8g2_ClearBuffer(g());
    u8g2_SetDrawColor(g(), 1);
    const int ascent = u8g2_GetAscent(g());
    u8g2_DrawStr(g(), kMargin, (row_h + ascent) / 2, line1);
    if (line2) u8g2_DrawStr(g(), kMargin, row_h + kRowGap + (row_h + ascent) / 2, line2);
    oled.flush();
}

void draw(const Reading& a, const Reading& b, float target_min_n, float target_max_n) {
    const int h = u8g2_GetDisplayHeight(g());
    const int row_h = (h - kRowGap) / 2;
    u8g2_ClearBuffer(g());
    row('A', a, target_min_n, target_max_n, 0, row_h);
    row('B', b, target_min_n, target_max_n, row_h + kRowGap, row_h);
    oled.flush();
}

}  // namespace hx2::ui
