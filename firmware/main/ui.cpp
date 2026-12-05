#include "ui.hpp"

#include <cctype>
#include <cmath>
#include <cstdio>

namespace hx2::ui {

namespace {

struct Layout {
    const uint8_t* font;
    int col;                      // character width, px
    int row_a, row_b, rule, row_d;  // baselines / rule y
    int tri;                      // delta triangle height
    int msg1, msg2;               // message() baselines
};
constexpr Layout kTall  = {u8g2_font_profont17_mr, 9, 15, 34, 40, 60, 10, 24, 48};
constexpr Layout kShort = {u8g2_font_6x10_mr, 6, 9, 20, 22, 31, 7, 13, 29};

display::Display oled;
const Layout*    L = &kTall;

u8g2_t* g() { return oled.u8g2(); }

void text(int col, int baseline, const char* s) {
    u8g2_DrawStr(g(), col * L->col, baseline, s);
}

void draw_delta(int x, int baseline) {   // outline triangle: the fonts have no glyph for it
    const int h = L->tri, w = h - (h & 1);
    u8g2_DrawLine(g(), x, baseline, x + w / 2, baseline - h);
    u8g2_DrawLine(g(), x + w / 2, baseline - h, x + w, baseline);
    u8g2_DrawLine(g(), x, baseline, x + w, baseline);
}

// Marker column: '=' stable, '~' settling, 'H' display held.
void row(char label, int baseline, const Reading& r, bool hold) {
    const char name[2] = {r.remote ? static_cast<char>(std::tolower(label)) : label, 0};
    text(0, baseline, name);
    if (!r.online) {
        text(2, baseline, r.remote ? "-- no peer" : "-- no hx --");
        return;
    }
    char buf[16];
    std::snprintf(buf, sizeof buf, "%7.2f N", r.tension_n);
    text(2, baseline, buf);
    const char mark[2] = {hold ? 'H' : (r.stable ? '=' : '~'), 0};
    text(13, baseline, mark);
}

}  // namespace

esp_err_t init(const display::Config& cfg) {
    const esp_err_t err = oled.init(cfg);
    if (err != ESP_OK) return err;
    L = u8g2_GetDisplayHeight(g()) < 64 ? &kShort : &kTall;
    u8g2_SetFont(g(), L->font);
    u8g2_SetFontMode(g(), 1);
    return ESP_OK;
}

void message(const char* line1, const char* line2) {
    u8g2_ClearBuffer(g());
    text(0, L->msg1, line1);
    if (line2) text(0, L->msg2, line2);
    oled.flush();
}

void draw(const Reading& a, const Reading& b, bool hold) {
    u8g2_ClearBuffer(g());
    row('A', L->row_a, a, hold);
    row('B', L->row_b, b, hold);
    u8g2_DrawHLine(g(), 0, L->rule, u8g2_GetDisplayWidth(g()));

    draw_delta(0, L->row_d);
    if (a.online && b.online) {
        const float d = a.tension_n - b.tension_n;
        const float mean = 0.5f * (a.tension_n + b.tension_n);
        char buf[16];
        std::snprintf(buf, sizeof buf, "%7.2f", d);
        text(2, L->row_d, buf);
        if (std::fabs(mean) > 0.5f) {
            std::snprintf(buf, sizeof buf, "%+4.0f%%", 100.0f * d / mean);
            u8g2_DrawStr(g(), u8g2_GetDisplayWidth(g()) - 5 * L->col, L->row_d, buf);
        }
    } else {
        text(2, L->row_d, "   --");
    }
    oled.flush();
}

}  // namespace hx2::ui
