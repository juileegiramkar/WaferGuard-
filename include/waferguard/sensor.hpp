#pragma once

#include <atomic>
#include <cstdint>
#include <optional>
#include <random>

#include "waferguard/chamber.hpp"
#include "waferguard/types.hpp"

namespace waferguard {

class Sensor {
public:
    virtual ~Sensor() = default;
    virtual SensorId id() const = 0;
    // Called only from that sensor's own sampling thread. May throw.
    virtual Reading read() = 0;
};

enum class SensorFaultMode { None, Dropout, Stuck, Spikes };

// Samples the chamber, adds Gaussian noise, and applies an injected fault.
// inject() may be called from any thread.
class SimulatedSensor : public Sensor {
public:
    SimulatedSensor(SensorId id, const Chamber& chamber, std::uint32_t seed);

    SensorId id() const override { return id_; }
    Reading read() override;
    void inject(SensorFaultMode mode) { fault_.store(mode); }

private:
    SensorId id_;
    const Chamber& chamber_;
    std::mt19937 rng_;
    std::normal_distribution<double> noise_;
    std::atomic<SensorFaultMode> fault_{SensorFaultMode::None};
    std::optional<double> last_value_;
    unsigned spike_counter_ = 0;
};

}  // namespace waferguard
