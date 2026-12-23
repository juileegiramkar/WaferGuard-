#pragma once

#include <optional>

#include "waferguard/types.hpp"

namespace waferguard {

struct ControlSettings {
    double temperature_setpoint_c = 350.0;
    double temperature_band_c = 5.0;
    double coolant_on_c = 370.0;
    double pressure_setpoint_mtorr = 100.0;
    double pressure_band_mtorr = 5.0;
};

// On/off control with hysteresis. Without a value for a loop, that loop's
// energy or gas source is switched off.
class ThresholdController {
public:
    explicit ThresholdController(ControlSettings settings = {}) : settings_(settings) {}

    Outputs update(std::optional<double> temperature_c, std::optional<double> pressure_mtorr);
    void reset() { outputs_ = kIdleOutputs; }

private:
    ControlSettings settings_;
    Outputs outputs_ = kIdleOutputs;
};

}  // namespace waferguard
