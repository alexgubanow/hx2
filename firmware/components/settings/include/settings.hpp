#pragma once
// Persistent per-board settings in NVS: which belt this board's probe measures, that
// probe's calibration, and the target tension the display is centred on. Stored under one versioned record, so a firmware with a
// different layout ignores old data instead of misreading it.

#include "esp_err.h"
#include "probe.hpp"

namespace settings {

struct Data {
    char belt = 'A';   // 'A' or 'B'
    probe::Calibration cal = probe::default_calibration();
    // Target belt tension range: the display centres on the middle and frames a row inside it.
    // Default: 9 mm GT2, 9..10 lbf.
    float target_min_n = 40.0f;
    float target_max_n = 44.5f;
};

esp_err_t init();                 // NVS flash init (erases it if the partition layout changed)
bool load(Data& out);             // false: nothing stored or incompatible; out is untouched
esp_err_t save(const Data& data);

}  // namespace settings
