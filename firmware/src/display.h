#pragma once
#include "config.h"

// What one row of the screen shows: from the local probe or from the peer board.
struct Reading {
    bool  online = false;
    float tensionN = 0.0f;
    bool  stable = false;
    bool  remote = false;   // came over the radio
};

namespace display {
void begin();
void message(const char* line1, const char* line2 = nullptr);
void draw(const Reading& a, const Reading& b, bool hold);
}
