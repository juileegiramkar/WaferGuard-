#include "waferguard/controller.hpp"

namespace waferguard {

Outputs ThresholdController::update(std::optional<double> temperature_c,
                                    std::optional<double> pressure_mtorr) {
    if (!temperature_c) {
        outputs_.heater = false;
    } else {
        const double t = *temperature_c;
        if (t <= settings_.temperature_setpoint_c - settings_.temperature_band_c) {
            outputs_.heater = true;
        } else if (t >= settings_.temperature_setpoint_c + settings_.temperature_band_c) {
            outputs_.heater = false;
        }
        if (t >= settings_.coolant_on_c) {
            outputs_.coolant = true;
        } else if (t <= settings_.temperature_setpoint_c) {
            outputs_.coolant = false;
        }
    }

    if (!pressure_mtorr) {
        outputs_.gas_valve = false;
    } else if (*pressure_mtorr <=
               settings_.pressure_setpoint_mtorr - settings_.pressure_band_mtorr) {
        outputs_.gas_valve = true;
    } else if (*pressure_mtorr >=
               settings_.pressure_setpoint_mtorr + settings_.pressure_band_mtorr) {
        outputs_.gas_valve = false;
    }

    outputs_.pump = true;
    return outputs_;
}

}  // namespace waferguard
