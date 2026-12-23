#pragma once

#include <mutex>

#include "waferguard/types.hpp"

namespace waferguard {

struct ChamberState {
    double time_s = 0.0;
    double temperature_c = 25.0;
    double pressure_mtorr = 20.0;
    double vibration_mm_s = 1.0;
};

// Process faults that act on the chamber itself rather than on a sensor.
struct Disturbance {
    double heat_c_per_s = 0.0;  // heater supply fault: bypasses the relay, not the interlock
    double leak_mtorr_per_s = 0.0;
    double vibration_mm_s = 0.0;
};

// Simplified first-order chamber physics. Thread-safe.
class Chamber {
public:
    explicit Chamber(ChamberState initial = {}) : state_(initial) {}

    // A tripped interlock cuts heater supply power, including a supply fault.
    void step(double dt_s, const Outputs& outputs, bool interlock_tripped = false);
    ChamberState state() const;
    void set_disturbance(const Disturbance& disturbance);

private:
    mutable std::mutex mutex_;
    ChamberState state_;
    Disturbance disturbance_;
};

}  // namespace waferguard
