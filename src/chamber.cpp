#include "waferguard/chamber.hpp"

#include <algorithm>

namespace waferguard {
namespace {
constexpr double kAmbientC = 25.0;
constexpr double kHeaterCPerS = 8.0;
constexpr double kCoolantCPerS = 1.0;
constexpr double kHeatLossPerS = 0.02;
constexpr double kGasMtorrPerS = 10.0;
constexpr double kPumpPerS = 0.05;
constexpr double kPumpVibration = 1.0;
}  // namespace

void Chamber::step(double dt_s, const Outputs& out, bool interlock_tripped) {
    std::lock_guard<std::mutex> lock(mutex_);

    const double heat = (out.heater ? kHeaterCPerS : 0.0) - (out.coolant ? kCoolantCPerS : 0.0) +
                        (interlock_tripped ? 0.0 : disturbance_.heat_c_per_s) -
                        kHeatLossPerS * (state_.temperature_c - kAmbientC);
    state_.temperature_c = std::max(kAmbientC, state_.temperature_c + heat * dt_s);

    const double gas = (out.gas_valve ? kGasMtorrPerS : 0.0) + disturbance_.leak_mtorr_per_s -
                       (out.pump ? kPumpPerS * state_.pressure_mtorr : 0.0);
    state_.pressure_mtorr = std::max(0.0, state_.pressure_mtorr + gas * dt_s);

    state_.vibration_mm_s = (out.pump ? kPumpVibration : 0.0) + disturbance_.vibration_mm_s;
    state_.time_s += dt_s;
}

ChamberState Chamber::state() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

void Chamber::set_disturbance(const Disturbance& disturbance) {
    std::lock_guard<std::mutex> lock(mutex_);
    disturbance_ = disturbance;
}

}  // namespace waferguard
