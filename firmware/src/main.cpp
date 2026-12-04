// HX2 - two-channel CoreXY belt tension meter
// One probe (HX711) per board. Two boards link over BLE (radio.h): each measures one belt,
// A or B (a saved setting), and both show A / B / Δ. Serial console for calibration.

#include <Arduino.h>
#include "config.h"
#include "channel.h"
#include "display.h"
#include "radio.h"
#include "storage.h"

static Channel probe('A');   // this board's probe; name() is its belt, 'A' or 'B'

static bool     hold = false;
static bool     streaming = false;
static bool     radioUp = false;
static uint32_t lastDraw = 0;

// ---- helpers --------------------------------------------------------------

static char peerChannel() { return probe.name() == 'A' ? 'B' : 'A'; }

// What to show for belt ch: our probe if it is that belt, else the peer's reading.
static Reading resolve(char ch) {
    Reading r;
    if (ch == probe.name()) {
        if (probe.online()) {
            r.online = true;
            r.tensionN = probe.tensionN();
            r.stable = probe.stable();
        }
    } else if (radio::remote(ch, r.tensionN, r.stable)) {
        r.online = true;
        r.remote = true;
    }
    return r;
}

// Tare our probe if the request covers it ('*' or our channel) and it answers.
static bool tareLocal(char which) {
    if (which != '*' && which != probe.name()) return false;
    return probe.online() && probe.tare();
}

// Tare here and ask the peer to tare too. "ok" means our probe was tared, or the
// request for the peer's channel went out over the radio.
static bool tareEverywhere(char which) {
    display::message("tare...");
    radio::requestTare(which);
    if (tareLocal(which)) return true;
    return which != probe.name() && radio::linked();
}

static void printStatus() {
    const Channel& c = probe;
    Serial.printf("%c (this board): offset=%ld cpn=%.2f s=%.2fmm d=%.3fmm k=%.4f | raw=%ld F=%.3fN T=%.2fN %s\n",
                  c.name(), (long)c.cal.offset, c.cal.countsPerN, c.cal.spanMm, c.cal.deflMm,
                  c.cal.k, (long)c.rawMean(), c.forceN(), c.tensionN(),
                  c.online() ? (c.stable() ? "stable" : "settling") : "OFFLINE");
    float t;
    bool st;
    if (radio::remote(peerChannel(), t, st)) {
        Serial.printf("%c (peer): T=%.2fN %s\n", peerChannel(), t, st ? "stable" : "settling");
    } else {
        Serial.printf("%c (peer): no data\n", peerChannel());
    }
    Serial.printf("radio: %s, %s, group %u, BLE %s\n", radioUp ? "up" : "DOWN",
                  radio::linked() ? "linked" : "no peer", LINK_GROUP, radio::address().c_str());
    Serial.printf("radio: %s\n", radio::stats().c_str());
    Serial.printf("chip: %u MHz, %.1f C\n", (unsigned)getCpuFrequencyMhz(), temperatureRead());
}

static void help() {
    Serial.println(F(
        "HX2 commands (the calibration commands act on this board's probe):\n"
        "  chan <a|b>            which belt this board's probe measures (then 'save')\n"
        "  tare [a|b]            zero both belts, or one (probes unloaded)\n"
        "  cal <grams>           known mass resting on the nose -> counts/N\n"
        "  rig <newtons>         probe clamped on a belt of known tension -> k\n"
        "  fix <s_mm> <d_mm>     set fixture geometry\n"
        "  show                  print calibration, live values and link state\n"
        "  save | load           persist / reload channel and calibration\n"
        "  stream                toggle CSV: ms,raw,TA,TB\n"
        "  help"));
}

static void ok(bool r) { Serial.println(r ? "ok" : "FAILED"); }

static char channelArg(const String& s) {
    if (s.equalsIgnoreCase("a")) return 'A';
    if (s.equalsIgnoreCase("b")) return 'B';
    return 0;
}

static void handleCommand(String line) {
    line.trim();
    if (line.isEmpty()) return;

    String tok[4];
    int n = 0;
    while (n < 4 && line.length()) {
        int sp = line.indexOf(' ');
        tok[n++] = sp < 0 ? line : line.substring(0, sp);
        line = sp < 0 ? "" : line.substring(sp + 1);
        line.trim();
    }
    const String& cmd = tok[0];

    if (cmd == "help") {
        help();
    } else if (cmd == "chan" && n == 2) {
        const char c = channelArg(tok[1]);
        if (c) probe.setName(c);
        ok(c != 0);
    } else if (cmd == "tare") {
        const char c = n >= 2 ? channelArg(tok[1]) : '*';
        ok(c && tareEverywhere(c));
    } else if (cmd == "cal" && n == 2) {
        display::message("cal...");
        ok(probe.calibrate(tok[1].toFloat() / 1000.0f * GRAVITY));
    } else if (cmd == "rig" && n == 2) {
        ok(probe.calibrateTension(tok[1].toFloat()));
    } else if (cmd == "fix" && n == 3) {
        const float s = tok[1].toFloat(), d = tok[2].toFloat();
        if (s > 0 && d > 0 && d < s / 2) {
            probe.cal.spanMm = s;
            probe.cal.deflMm = d;
            ok(true);
        } else {
            ok(false);
        }
    } else if (cmd == "show") {
        printStatus();
    } else if (cmd == "save") {
        ok(storage::save(probe.name(), probe.cal));
    } else if (cmd == "load") {
        char c = probe.name();
        const bool r = storage::load(c, probe.cal);
        if (r) probe.setName(c);
        ok(r);
    } else if (cmd == "stream") {
        streaming = !streaming;
        if (streaming) Serial.println("ms,raw,TA,TB");
    } else {
        Serial.println("? (try 'help')");
    }
}

static void pollSerial() {
    static String buf;
    while (Serial.available()) {
        char c = static_cast<char>(Serial.read());
        if (c == '\n' || c == '\r') {
            if (buf.length()) handleCommand(buf);
            buf = "";
        } else if (buf.length() < 64) {
            buf += c;
        }
    }
}

// Short press: tare both belts (here and on the peer). Long press: toggle display hold.
static void pollButton() {
    static bool     wasDown = false;
    static uint32_t downAt = 0;
    static bool     longFired = false;
    const bool down = digitalRead(PIN_BUTTON) == LOW;
    const uint32_t now = millis();

    if (down && !wasDown) {
        downAt = now;
        longFired = false;
    } else if (down && !longFired && now - downAt > LONG_PRESS_MS) {
        hold = !hold;
        longFired = true;
    } else if (!down && wasDown && !longFired && now - downAt > 30) {
        tareEverywhere('*');
    }
    wasDown = down;
}

// ---- main -----------------------------------------------------------------

void setup() {
    // 80 MHz is the lowest clock BLE runs at and plenty for 10 SPS: about a third of the
    // CPU power of the default 240 MHz, and the chip runs much cooler.
    setCpuFrequencyMhz(CPU_MHZ);
    Serial.begin(115200);
    pinMode(PIN_BUTTON, INPUT_PULLUP);

    display::begin();
    display::message("HX2", "booting");

    probe.begin(PIN_HX_DOUT, PIN_HX_SCK);

    storage::begin();
    char ch = probe.name();
    const bool loaded = storage::load(ch, probe.cal);
    probe.setName(ch);
    radioUp = radio::begin();

    // Power-up tare, like a kitchen scale: whatever is on the probe at boot is zero.
    // The saved offset is only a fallback if the HX711 doesn't answer in time.
    display::message("HX2", "zeroing...");
    const bool zeroed = probe.tare();

    delay(300);
    Serial.println(loaded ? "HX2: calibration loaded" : "HX2: no calibration, using defaults");
    Serial.printf("HX2: this board measures belt %c, power-up tare %s\n", probe.name(), zeroed ? "ok" : "no data");
    Serial.printf("HX2: radio %s, BLE %s\n", radioUp ? "up" : "DOWN", radio::address().c_str());
    help();
}

void loop() {
    const bool fresh = probe.poll();
    if (fresh) radio::publish(probe.name(), probe.tensionN(), probe.stable());

    radio::poll();
    if (const char t = radio::takeTareRequest()) {
        display::message("tare...");
        tareLocal(t);
    }

    const Reading ra = resolve('A');
    const Reading rb = resolve('B');

    if (streaming && fresh) {
        Serial.printf("%lu,%ld,%.3f,%.3f\n", (unsigned long)millis(), (long)probe.lastRaw(),
                      ra.online ? ra.tensionN : NAN, rb.online ? rb.tensionN : NAN);
    }

    pollSerial();
    pollButton();

    // Hold freezes the screen on the values at the moment of the long press, so
    // you can read it after pulling the probe out of a cramped printer.
    static bool heldFrameDrawn = false;
    if (hold) {
        if (!heldFrameDrawn) {
            display::draw(ra, rb, true);
            heldFrameDrawn = true;
        }
    } else {
        heldFrameDrawn = false;
        if (millis() - lastDraw >= DRAW_INTERVAL_MS) {
            lastDraw = millis();
            display::draw(ra, rb, false);
        }
    }

    // Nothing here needs sub-millisecond reaction (samples come at 10 SPS), so sleep a tick:
    // the idle task halts the CPU instead of loop() spinning at full speed.
    delay(LOOP_SLEEP_MS);
}
