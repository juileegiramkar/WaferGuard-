#pragma once

#include <optional>

#include "waferguard/types.hpp"

namespace waferguard {

struct SensorLimits {
    double physical_min;
    double physical_max;
    double warning_high;
    double critical_high;
    double hysteresis;  // a warning clears only below warning_high - hysteresis

    // Plausibility: a sample may differ from the last trusted one by at most
    // max_step + max_rate * elapsed. Leave max_rate empty to disable the check.
    double max_step = 0.0;
    std::optional<double> max_rate = std::nullopt;

    int critical_samples = 3;  // consecutive samples needed to confirm
    int unusable_samples = 3;  // consecutive unusable samples before SensorFault
    int stuck_samples = 25;    // identical samples before Stuck
};

SensorLimits default_limits(SensorId id);

// Turns raw samples from one sensor into a health verdict. Not thread-safe:
// each sampling thread owns one evaluator.
class SensorEvaluator {
public:
    explicit SensorEvaluator(SensorLimits limits) : limits_(limits) {}

    SensorHealth evaluate(const Reading& reading);

private:
    SensorHealth unusable(Condition condition);

    SensorLimits limits_;
    std::optional<double> trusted_;
    double trusted_time_s_ = 0.0;
    std::optional<double> previous_raw_;
    int unusable_count_ = 0;
    int critical_count_ = 0;
    int identical_count_ = 1;
    bool warning_active_ = false;
};

}  // namespace waferguard
