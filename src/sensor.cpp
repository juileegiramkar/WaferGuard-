#include "waferguard/sensor.hpp"

namespace waferguard {
namespace {
constexpr unsigned kSpikeEvery = 10;
constexpr double kSpikeSize = 500.0;

double noise_sigma(SensorId id) {
    switch (id) {
        case SensorId::Temperature: return 0.3;
        case SensorId::Pressure: return 0.3;
        case SensorId::Vibration: return 0.05;
    }
    return 0.0;
}

double true_value(SensorId id, const ChamberState& s) {
    switch (id) {
        case SensorId::Temperature: return s.temperature_c;
        case SensorId::Pressure: return s.pressure_mtorr;
        case SensorId::Vibration: return s.vibration_mm_s;
    }
    return 0.0;
}
}  // namespace

SimulatedSensor::SimulatedSensor(SensorId id, const Chamber& chamber, std::uint32_t seed)
    : id_(id), chamber_(chamber), rng_(seed), noise_(0.0, noise_sigma(id)) {}

Reading SimulatedSensor::read() {
    const ChamberState state = chamber_.state();
    const SensorFaultMode fault = fault_.load();

    if (fault == SensorFaultMode::Dropout) return {std::nullopt, state.time_s};
    if (fault == SensorFaultMode::Stuck && last_value_) return {last_value_, state.time_s};

    double value = true_value(id_, state) + noise_(rng_);
    last_value_ = value;
    if (fault == SensorFaultMode::Spikes && ++spike_counter_ % kSpikeEvery == 0) {
        value += kSpikeSize;
    }
    return {value, state.time_s};
}

}  // namespace waferguard
