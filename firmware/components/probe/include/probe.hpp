#pragma once
// One belt-tension probe: moving window over raw HX711 counts, stability, calibration,
// and the 3-point fixture math (docs/measurement.md). No hardware access.

#include <cstddef>
#include <cstdint>

namespace probe {

struct Calibration {
    int32_t offset;        // raw counts at zero load (tare)
    float   counts_per_n;  // raw counts per newton of nose force (sign follows the cell wiring; readings are unsigned)
    float   span_mm;       // fixture anvil spacing s
    float   defl_mm;       // fixture hard-stop deflection d
    float   k;             // end-to-end correction from the tension rig (1.0 = none)
};

Calibration default_calibration();

// Belt tension from nose force for a 3-point fixture: T = k * F / (2 sin(theta)),
// with sin(theta) = d / sqrt(d^2 + (s/2)^2).
float tension_from_force(float force_n, const Calibration& c);

struct Params {
    uint8_t  window;           // samples in the moving window (<= kMaxWindow)
    float    stable_spread_n;  // max-min tension in a full window below this => stable
    uint32_t timeout_ms;       // no sample for this long => offline
};

class Probe {
public:
    static constexpr size_t kMaxWindow = 32;

    explicit Probe(const Params& params);

    void add(int32_t raw, uint32_t now_ms);
    void clear();

    bool    online(uint32_t now_ms) const;
    bool    stable(uint32_t now_ms) const;
    int32_t last_raw() const { return last_raw_; }
    int32_t raw_mean() const;
    float   force_n() const;     // filtered nose force, magnitude (>= 0)
    float   tension_n() const;   // filtered belt tension, magnitude (>= 0)
    float   spread_n() const;    // tension max-min over the window

    Calibration cal = default_calibration();

private:
    float counts_to_tension(float counts) const;

    Params   params_;
    int32_t  buf_[kMaxWindow] = {};
    uint8_t  count_ = 0;
    uint8_t  head_ = 0;
    int32_t  last_raw_ = 0;
    uint32_t last_ms_ = 0;
};

// Averages a fixed number of raw samples, for tare and calibration captures.
class Averager {
public:
    void start(uint8_t samples);
    void cancel() { target_ = 0; }
    bool active() const { return target_ != 0; }
    bool add(int32_t raw);           // true when the last sample has arrived
    int32_t mean() const;

private:
    int64_t sum_ = 0;
    uint8_t count_ = 0;
    uint8_t target_ = 0;
};

// Calibration steps. Each returns false and leaves c unchanged if the input makes no sense.
bool calibrate_force(Calibration& c, int32_t loaded_mean, float known_force_n);   // known mass on the nose
bool calibrate_tension(Calibration& c, float measured_tension_n, float known_tension_n);  // rig, measured with k = 1
bool set_geometry(Calibration& c, float span_mm, float defl_mm);
void reset_calibration(Calibration& c);   // defaults for everything but the tare offset

}  // namespace probe
