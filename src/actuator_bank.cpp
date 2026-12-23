#include "waferguard/actuator_bank.hpp"

namespace waferguard {

bool ActuatorBank::apply(const Outputs& command) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (tripped_) return false;
    commanded_ = command;
    return true;
}

void ActuatorBank::trip() {
    std::lock_guard<std::mutex> lock(mutex_);
    tripped_ = true;
    commanded_ = kSafeOutputs;
}

void ActuatorBank::clear_trip() {
    std::lock_guard<std::mutex> lock(mutex_);
    tripped_ = false;
    commanded_ = kIdleOutputs;
}

bool ActuatorBank::tripped() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return tripped_;
}

Outputs ActuatorBank::commanded() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return commanded_;
}

Outputs ActuatorBank::readback() const {
    std::lock_guard<std::mutex> lock(mutex_);
    Outputs actual = commanded_;
    if (!tripped_ && heater_stuck_) actual.heater = *heater_stuck_;
    return actual;
}

void ActuatorBank::set_heater_stuck(std::optional<bool> position) {
    std::lock_guard<std::mutex> lock(mutex_);
    heater_stuck_ = position;
}

}  // namespace waferguard
