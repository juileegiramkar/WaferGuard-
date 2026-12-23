#pragma once

#include <mutex>
#include <optional>

#include "waferguard/types.hpp"

namespace waferguard {

// Owns the actuator outputs and the hardware-style safety interlock.
// Thread-safe. Once tripped, commands are refused until clear_trip().
class ActuatorBank {
public:
    // Returns false, changing nothing, while the interlock is tripped.
    bool apply(const Outputs& command);

    // Atomically forces safe outputs and latches. The interlock is upstream of
    // the control relays, so it overrides a stuck relay.
    void trip();
    void clear_trip();
    bool tripped() const;

    Outputs commanded() const;
    Outputs readback() const;  // what the hardware is really doing

    // Fault injection: hold the heater relay in one position.
    void set_heater_stuck(std::optional<bool> position);

private:
    mutable std::mutex mutex_;
    Outputs commanded_ = kIdleOutputs;
    std::optional<bool> heater_stuck_;
    bool tripped_ = false;
};

}  // namespace waferguard
