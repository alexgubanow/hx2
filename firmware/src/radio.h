#pragma once
#include <Arduino.h>

// Board-to-board link over BLE (radio.cpp). Each board sends the readings of its local
// probes; a channel with no local probe is filled in from the peer. Boards only link
// with the same LINK_GROUP (config.h).
namespace radio {

bool begin();                                   // false => radio unavailable, run standalone
void poll();                                    // call from loop(): finds and connects the peer
bool linked();                                  // connected to a peer right now
String address();                               // this board's BLE address
String stats();                                 // link counters, for `show`

void publish(char channel, float tensionN, bool stable);
void requestTare(char channel);                 // 'A', 'B' or '*' (all)

// Latest peer reading for a channel, if younger than LINK_TIMEOUT_MS.
bool remote(char channel, float& tensionN, bool& stable);

// Tare request from the peer: returns 0 if none, else 'A', 'B' or '*'. Clears it.
char takeTareRequest();

}  // namespace radio
