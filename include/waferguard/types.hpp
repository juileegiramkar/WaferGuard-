#pragma once

#include <array>
#include <cstddef>
#include <optional>

namespace waferguard {

enum class SensorId { Temperature, Pressure, Vibration };
inline constexpr std::size_t kSensorCount = 3;
inline constexpr std::array<SensorId, kSensorCount> kAllSensors{
    SensorId::Temperature, SensorId::Pressure, SensorId::Vibration};
constexpr std::size_t index(SensorId id) { return static_cast<std::size_t>(id); }

// One sample. An empty value means the sensor did not respond.
struct Reading {
    std::optional<double> value;
    double time_s = 0.0;  // simulated process time
};

enum class Severity { Ok, Warning, Critical };

enum class Condition {
    Ok,
    HighWarning,   // above the warning limit
    HighCritical,  // above the critical limit for several samples
    Spike,         // implausible jump, sample ignored
    Invalid,       // missing, non-finite or physically impossible sample
    SensorFault,   // too many unusable samples in a row
    Stuck,         // output frozen
    Stale          // no samples arriving at all
};

struct SensorHealth {
    Severity severity = Severity::Ok;
    Condition condition = Condition::Ok;
    std::optional<double> trusted_value;  // last plausible value
};

struct Outputs {
    bool heater = false;
    bool gas_valve = false;
    bool pump = true;
    bool coolant = false;

    friend bool operator==(const Outputs& a, const Outputs& b) {
        return a.heater == b.heater && a.gas_valve == b.gas_valve && a.pump == b.pump &&
               a.coolant == b.coolant;
    }
    friend bool operator!=(const Outputs& a, const Outputs& b) { return !(a == b); }
};

// Idle: no heat or gas, vacuum held.
inline constexpr Outputs kIdleOutputs{false, false, true, false};
// Emergency stop: remove energy and gas, keep evacuating and cooling.
inline constexpr Outputs kSafeOutputs{false, false, true, true};

enum class SystemState { Idle, Running, Warning, EmergencyStop };

constexpr const char* to_string(SensorId id) {
    switch (id) {
        case SensorId::Temperature: return "temperature";
        case SensorId::Pressure: return "pressure";
        case SensorId::Vibration: return "vibration";
    }
    return "unknown";
}

constexpr const char* to_string(Severity s) {
    switch (s) {
        case Severity::Ok: return "ok";
        case Severity::Warning: return "warning";
        case Severity::Critical: return "critical";
    }
    return "unknown";
}

constexpr const char* to_string(Condition c) {
    switch (c) {
        case Condition::Ok: return "ok";
        case Condition::HighWarning: return "high_warning";
        case Condition::HighCritical: return "high_critical";
        case Condition::Spike: return "spike";
        case Condition::Invalid: return "invalid";
        case Condition::SensorFault: return "sensor_fault";
        case Condition::Stuck: return "stuck";
        case Condition::Stale: return "stale";
    }
    return "unknown";
}

constexpr const char* to_string(SystemState s) {
    switch (s) {
        case SystemState::Idle: return "IDLE";
        case SystemState::Running: return "RUNNING";
        case SystemState::Warning: return "WARNING";
        case SystemState::EmergencyStop: return "EMERGENCY_STOP";
    }
    return "UNKNOWN";
}

}  // namespace waferguard
