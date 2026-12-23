#include "waferguard/sensor_evaluator.hpp"

#include <algorithm>
#include <cmath>

namespace waferguard {

SensorLimits default_limits(SensorId id) {
    switch (id) {
        case SensorId::Temperature: {
            SensorLimits l{-50.0, 1200.0, 370.0, 400.0, 5.0};
            l.max_step = 5.0;
            l.max_rate = 25.0;
            return l;
        }
        case SensorId::Pressure: {
            SensorLimits l{-5.0, 1000.0, 130.0, 200.0, 5.0};
            l.max_step = 5.0;
            l.max_rate = 50.0;
            return l;
        }
        case SensorId::Vibration:
            break;
    }
    // Vibration can genuinely jump, so it has no plausibility check.
    return SensorLimits{-1.0, 100.0, 3.0, 6.0, 0.5};
}

SensorHealth SensorEvaluator::unusable(Condition condition) {
    ++unusable_count_;
    if (unusable_count_ >= limits_.unusable_samples) {
        return {Severity::Critical, Condition::SensorFault, trusted_};
    }
    return {Severity::Warning, condition, trusted_};
}

SensorHealth SensorEvaluator::evaluate(const Reading& reading) {
    if (!reading.value || !std::isfinite(*reading.value) ||
        *reading.value < limits_.physical_min || *reading.value > limits_.physical_max) {
        previous_raw_.reset();
        identical_count_ = 1;
        return unusable(Condition::Invalid);
    }
    const double value = *reading.value;

    // Exact comparison is intended: a live analogue signal always carries noise.
    identical_count_ = (previous_raw_ && *previous_raw_ == value) ? identical_count_ + 1 : 1;
    previous_raw_ = value;

    if (trusted_ && limits_.max_rate) {
        const double elapsed = std::max(0.0, reading.time_s - trusted_time_s_);
        const double allowed = limits_.max_step + *limits_.max_rate * elapsed;
        if (std::abs(value - *trusted_) > allowed) return unusable(Condition::Spike);
    }

    unusable_count_ = 0;
    trusted_ = value;
    trusted_time_s_ = reading.time_s;

    critical_count_ = value >= limits_.critical_high ? critical_count_ + 1 : 0;
    if (value >= limits_.warning_high) {
        warning_active_ = true;
    } else if (value < limits_.warning_high - limits_.hysteresis) {
        warning_active_ = false;
    }

    if (critical_count_ >= limits_.critical_samples) {
        return {Severity::Critical, Condition::HighCritical, trusted_};
    }
    if (identical_count_ >= limits_.stuck_samples) {
        return {Severity::Critical, Condition::Stuck, trusted_};
    }
    if (warning_active_) return {Severity::Warning, Condition::HighWarning, trusted_};
    return {Severity::Ok, Condition::Ok, trusted_};
}

}  // namespace waferguard
