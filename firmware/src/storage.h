#pragma once
#include "channel.h"

// Calibration persisted in flash (Arduino-ESP32 EEPROM emulation, backed by an NVS blob).
namespace storage {
void begin();
bool load(char& channel, ChannelCal& cal);   // false => defaults kept
bool save(char channel, const ChannelCal& cal);
}
