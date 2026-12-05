#include "probe.hpp"

#include <algorithm>
#include <cmath>

namespace probe {

Calibration default_calibration() {
    // counts_per_n is a placeholder: a 1 kg / 1 mV/V cell on an HX711 at gain 128 gives
    // very roughly 400-450 counts per gram. Calibrate before trusting the numbers.
    constexpr float kGravity = 9.80665f;
    return Calibration{0, 430.0f * 1000.0f / kGravity, 80.0f, 2.5f, 1.0f};
}

float tension_from_force(float force_n, const Calibration& c) {
    const float half = c.span_mm * 0.5f;
    const float sin_t = c.defl_mm / std::sqrt(c.defl_mm * c.defl_mm + half * half);
    return c.k * force_n / (2.0f * sin_t);
}

Probe::Probe(const Params& params) : params_(params) {
    if (params_.window == 0 || params_.window > kMaxWindow) params_.window = kMaxWindow;
}

void Probe::add(int32_t raw, uint32_t now_ms) {
    last_raw_ = raw;
    last_ms_ = now_ms;
    buf_[head_] = raw;
    head_ = static_cast<uint8_t>((head_ + 1) % params_.window);
    if (count_ < params_.window) ++count_;
}

void Probe::clear() {
    count_ = 0;
    head_ = 0;
}

bool Probe::online(uint32_t now_ms) const {
    return count_ > 0 && now_ms - last_ms_ < params_.timeout_ms;
}

bool Probe::stable(uint32_t now_ms) const {
    return online(now_ms) && count_ == params_.window && spread_n() < params_.stable_spread_n;
}

int32_t Probe::raw_mean() const {
    if (count_ == 0) return 0;
    int64_t sum = 0;
    for (uint8_t i = 0; i < count_; ++i) sum += buf_[i];
    return static_cast<int32_t>(sum / count_);
}

float Probe::counts_to_tension(float counts) const {
    return tension_from_force((counts - static_cast<float>(cal.offset)) / cal.counts_per_n, cal);
}

// Readings are magnitudes. Which way the cell bends depends on its wiring and on how the
// probe is loaded: the calibration mass and a belt press the nose in opposite directions
// (probe v1), and only the size of the load matters.
float Probe::force_n() const {
    return std::fabs((static_cast<float>(raw_mean()) - static_cast<float>(cal.offset)) / cal.counts_per_n);
}

float Probe::tension_n() const { return std::fabs(counts_to_tension(static_cast<float>(raw_mean()))); }

float Probe::spread_n() const {
    if (count_ == 0) return INFINITY;
    const auto [lo, hi] = std::minmax_element(buf_, buf_ + count_);
    return std::fabs(counts_to_tension(static_cast<float>(*hi)) - counts_to_tension(static_cast<float>(*lo)));
}

void Averager::start(uint8_t samples) {
    sum_ = 0;
    count_ = 0;
    target_ = samples;
}

bool Averager::add(int32_t raw) {
    if (!active()) return false;
    sum_ += raw;
    return ++count_ >= target_;
}

int32_t Averager::mean() const { return count_ ? static_cast<int32_t>(sum_ / count_) : 0; }

bool calibrate_force(Calibration& c, int32_t loaded_mean, float known_force_n) {
    if (!(known_force_n > 0.0f)) return false;
    const float delta = static_cast<float>(loaded_mean - c.offset);
    if (std::fabs(delta) < 500.0f) return false;   // nothing on the probe, or not tared
    c.counts_per_n = delta / known_force_n;        // sign handles swapped A+/A-
    return true;
}

bool calibrate_tension(Calibration& c, float measured_tension_n, float known_tension_n) {
    if (!(known_tension_n > 0.0f) || !(measured_tension_n > 0.1f)) return false;
    c.k = known_tension_n / measured_tension_n;
    return true;
}

void reset_calibration(Calibration& c) {
    const int32_t offset = c.offset;
    c = default_calibration();
    c.offset = offset;
}

bool set_geometry(Calibration& c, float span_mm, float defl_mm) {
    if (!(span_mm > 0.0f) || !(defl_mm > 0.0f) || !(defl_mm < span_mm / 2.0f)) return false;
    c.span_mm = span_mm;
    c.defl_mm = defl_mm;
    return true;
}

}  // namespace probe
