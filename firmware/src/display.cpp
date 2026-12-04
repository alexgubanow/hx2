#include "display.h"
#include <U8g2lib.h>
#include <SPI.h>
#include <Wire.h>
#include <math.h>

// The panel is chosen at build time, one PlatformIO env each (see platformio.ini).
// I2C: U8g2 passes the pins to Wire.begin(sda, scl) itself.
#if defined(HX2_OLED_SSD1306_128X32_I2C)        // 0.91"
static U8G2_SSD1306_128X32_UNIVISION_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE, PIN_SCL, PIN_SDA);
#elif defined(HX2_OLED_SSD1306_128X64_I2C)      // 0.96"
static U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE, PIN_SCL, PIN_SDA);
#elif defined(HX2_OLED_SH1106_128X64_SPI)       // 1.3". An SSD1309 panel: U8G2_SSD1309_128X64_NONAME0_F_4W_HW_SPI
static U8G2_SH1106_128X64_NONAME_F_4W_HW_SPI oled(U8G2_R0, U8X8_PIN_NONE, PIN_OLED_DC, PIN_OLED_RST);   // CS tied low
#define HX2_OLED_SPI
#else
#error "No display selected: build one of the envs in platformio.ini"
#endif

namespace {

// Same screen on both heights: rows A, B, a rule, then delta. Columns are in characters.
struct Layout {
    const uint8_t* font;
    int col;                     // character width, px
    int rowA, rowB, rule, rowD;  // baselines / rule y
    int tri;                     // delta triangle height
    int msg1, msg2;              // message() baselines
};
// 128x64: monospace "terminal" font, 9 px wide => 14 columns.
constexpr Layout TALL  = {u8g2_font_profont17_mr, 9, 15, 34, 40, 60, 10, 24, 48};
// 128x32: 6x10 font, 21 columns.
constexpr Layout SHORT = {u8g2_font_6x10_mr, 6, 9, 20, 22, 31, 7, 13, 29};
const Layout* L = &TALL;

void drawDelta(int x, int baseline) {   // outline triangle, the font has no glyph for it
    const int h = L->tri, w = h - (h & 1);   // even width so the apex sits on a pixel
    oled.drawLine(x, baseline, x + w / 2, baseline - h);
    oled.drawLine(x + w / 2, baseline - h, x + w, baseline);
    oled.drawLine(x, baseline, x + w, baseline);
}

// Marker column: '=' stable, '~' settling, 'H' display held.
// A lower-case label means the value comes from the other board over the radio.
void row(char label, int baseline, const Reading& r, bool hold) {
    char buf[16];
    oled.setCursor(0, baseline);
    oled.print(r.remote ? static_cast<char>(tolower(label)) : label);
    if (!r.online) {
        oled.setCursor(2 * L->col, baseline);
        oled.print("-- no hx --");
        return;
    }
    snprintf(buf, sizeof buf, "%7.2f N", r.tensionN);
    oled.setCursor(2 * L->col, baseline);
    oled.print(buf);
    oled.setCursor(13 * L->col, baseline);
    oled.print(hold ? 'H' : (r.stable ? '=' : '~'));
}
}  // namespace

namespace display {

void begin() {
#if defined(HX2_OLED_SPI)
    // U8g2 calls SPI.begin() with the core's default pins; starting the bus first
    // with ours makes that a no-op. No MISO: the panel is write-only.
    SPI.begin(PIN_OLED_SCK, -1, PIN_OLED_MOSI, -1);
#endif
    oled.begin();
    L = oled.getDisplayHeight() < 64 ? &SHORT : &TALL;
    oled.setFont(L->font);
}

void message(const char* line1, const char* line2) {
    oled.clearBuffer();
    oled.setCursor(0, L->msg1);
    oled.print(line1);
    if (line2) {
        oled.setCursor(0, L->msg2);
        oled.print(line2);
    }
    oled.sendBuffer();
}

void draw(const Reading& a, const Reading& b, bool hold) {
    oled.clearBuffer();
    row('A', L->rowA, a, hold);
    row('B', L->rowB, b, hold);
    oled.drawHLine(0, L->rule, oled.getDisplayWidth());

    drawDelta(0, L->rowD);
    if (a.online && b.online) {
        const float ta = a.tensionN;
        const float tb = b.tensionN;
        const float d = ta - tb;
        const float mean = 0.5f * (ta + tb);
        char buf[16];
        snprintf(buf, sizeof buf, "%7.2f", d);
        oled.setCursor(2 * L->col, L->rowD);
        oled.print(buf);
        if (fabsf(mean) > 0.5f) {
            snprintf(buf, sizeof buf, "%+4.0f%%", 100.0f * d / mean);
            oled.setCursor(oled.getDisplayWidth() - 5 * L->col, L->rowD);
            oled.print(buf);
        }
    } else {
        oled.setCursor(2 * L->col, L->rowD);
        oled.print("   --");
    }
    oled.sendBuffer();
}

}  // namespace display
