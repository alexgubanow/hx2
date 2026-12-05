#pragma once
// Persistent per-board settings in NVS: which belt this board's probe measures, and
// that probe's calibration. Stored under one versioned record, so a firmware with a
// different layout ignores old data instead of misreading it.

#include "esp_err.h"
#include "probe.hpp"

namespace settings {

struct Data {
    char belt = 'A';   // 'A' or 'B'
    probe::Calibration cal = probe::default_calibration();
};

esp_err_t init();                 // NVS flash init (erases it if the partition layout changed)
bool load(Data& out);             // false: nothing stored or incompatible; out is untouched
esp_err_t save(const Data& data);

}  // namespace settings
