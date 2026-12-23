#include "waferguard/monitor_system.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <stdexcept>
#include <utility>

#include "waferguard/sensor_evaluator.hpp"

namespace waferguard {

MonitorSystem::MonitorSystem(Chamber& chamber, ActuatorBank& actuators, Logger& logger,
                             std::vector<std::unique_ptr<Sensor>> sensors, SystemConfig config)
    : chamber_(chamber),
      actuators_(actuators),
      logger_(logger),
      sensors_(std::move(sensors)),
      config_(config),
      controller_(config.control) {
    std::array<int, kSensorCount> seen{};
    for (const auto& sensor : sensors_) {
        if (!sensor) throw std::invalid_argument("null sensor");
        ++seen[index(sensor->id())];
    }
    if (std::any_of(seen.begin(), seen.end(), [](int n) { return n != 1; })) {
        throw std::invalid_argument("exactly one sensor of each type is required");
    }
}

MonitorSystem::~MonitorSystem() { stop(); }

void MonitorSystem::start() {
    if (!threads_.empty()) throw std::logic_error("already started");
    store_.restart_clock();
    logger_.log(LogLevel::Info, "monitoring_started");
    try {
        threads_.reserve(sensors_.size() + 2);
        for (auto& sensor : sensors_) {
            threads_.emplace_back([this, s = sensor.get()] { sensor_loop(*s); });
        }
        threads_.emplace_back([this] { control_loop(); });
        threads_.emplace_back([this] { simulation_loop(); });
    } catch (...) {
        stop();
        throw;
    }
}

void MonitorSystem::stop() {
    if (threads_.empty()) return;
    store_.request_stop();
    for (std::thread& thread : threads_) thread.join();
    threads_.clear();

    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != SystemState::EmergencyStop) {
        controller_.reset();
        actuators_.apply(kIdleOutputs);
        set_state_locked(SystemState::Idle);
    }
    logger_.log(LogLevel::Info, "monitoring_stopped");
}

bool MonitorSystem::start_process() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != SystemState::Idle) return false;
    const Snapshot snap = store_.snapshot();
    for (const SensorId id : kAllSensors) {
        if (!snap[id].received || effective_health(snap[id]).severity != Severity::Ok) {
            logger_.log(LogLevel::Warning, "start_refused", {{"sensor", to_string(id)}});
            return false;
        }
    }
    set_state_locked(SystemState::Running);
    return true;
}

void MonitorSystem::emergency_stop(const std::string& reason) {
    std::lock_guard<std::mutex> lock(mutex_);
    emergency_stop_locked(reason);
}

void MonitorSystem::emergency_stop_locked(const std::string& reason) {
    if (state_ == SystemState::EmergencyStop) return;
    actuators_.trip();  // make safe first, report afterwards
    stop_reason_ = reason;
    set_state_locked(SystemState::EmergencyStop);
    logger_.log(LogLevel::Error, "emergency_stop", {{"reason", reason}});
}

bool MonitorSystem::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != SystemState::EmergencyStop) return false;
    const Snapshot snap = store_.snapshot();
    for (const SensorId id : kAllSensors) {
        if (!snap[id].received || effective_health(snap[id]).severity == Severity::Critical) {
            logger_.log(LogLevel::Warning, "reset_refused", {{"sensor", to_string(id)}});
            return false;
        }
    }
    controller_.reset();
    mismatch_count_ = 0;
    stop_reason_.clear();
    actuators_.clear_trip();
    set_state_locked(SystemState::Idle);
    return true;
}

SystemState MonitorSystem::state() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

std::string MonitorSystem::stop_reason() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return stop_reason_;
}

void MonitorSystem::set_state_locked(SystemState next) {
    if (state_ == next) return;
    logger_.log(LogLevel::Info, "state_changed",
                {{"from", to_string(state_)}, {"to", to_string(next)}});
    state_ = next;
}

SensorHealth MonitorSystem::effective_health(const SensorEntry& entry) const {
    if (SteadyClock::now() - entry.updated > config_.stale_after) {
        return {Severity::Critical, Condition::Stale, entry.health.trusted_value};
    }
    return entry.health;
}

void MonitorSystem::sensor_loop(Sensor& sensor) {
    SensorEvaluator evaluator(default_limits(sensor.id()));
    Condition last = Condition::Ok;
    do {
        Reading reading;
        try {
            reading = sensor.read();
        } catch (const std::exception& e) {
            logger_.log(LogLevel::Warning, "sensor_read_failed",
                        {{"sensor", to_string(sensor.id())}, {"error", e.what()}});
        } catch (...) {
            logger_.log(LogLevel::Warning, "sensor_read_failed",
                        {{"sensor", to_string(sensor.id())}});
        }
        const SensorHealth health = evaluator.evaluate(reading);
        store_.publish(sensor.id(), health);

        if (health.condition != last) {
            const LogLevel level = health.severity == Severity::Critical  ? LogLevel::Error
                                   : health.severity == Severity::Warning ? LogLevel::Warning
                                                                          : LogLevel::Info;
            logger_.log(level, "sensor_condition",
                        {{"sensor", to_string(sensor.id())},
                         {"condition", to_string(health.condition)},
                         {"value", reading.value.value_or(std::nan(""))},
                         {"process_time_s", reading.time_s}});
            last = health.condition;
        }
    } while (!store_.sleep_or_stop(config_.sample_period));
}

void MonitorSystem::control_loop() {
    std::uint64_t version = 0;
    while (!store_.stop_requested()) {
        const Snapshot snap = store_.wait_for_update(version, config_.control_timeout);
        version = snap.version;
        try {
            control_cycle(snap);
        } catch (const std::exception& e) {
            emergency_stop(std::string("control_error: ") + e.what());
        }
    }
}

void MonitorSystem::control_cycle(const Snapshot& snapshot) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ == SystemState::EmergencyStop) return;  // latched

    bool warning = false;
    for (const SensorId id : kAllSensors) {
        const SensorHealth health = effective_health(snapshot[id]);
        if (health.severity == Severity::Critical) {
            emergency_stop_locked(std::string(to_string(id)) + ":" + to_string(health.condition));
            return;
        }
        warning = warning || health.severity == Severity::Warning;
    }

    // Compare last cycle's command with what the hardware reports.
    mismatch_count_ = actuators_.readback() != actuators_.commanded() ? mismatch_count_ + 1 : 0;
    if (mismatch_count_ >= config_.actuator_mismatch_cycles) {
        emergency_stop_locked("actuator:readback_mismatch");
        return;
    }

    if (state_ == SystemState::Idle) {
        actuators_.apply(kIdleOutputs);
        return;
    }
    set_state_locked(warning ? SystemState::Warning : SystemState::Running);
    const Outputs before = actuators_.commanded();
    const Outputs next =
        controller_.update(snapshot[SensorId::Temperature].health.trusted_value,
                           snapshot[SensorId::Pressure].health.trusted_value);
    actuators_.apply(next);
    if (next != before) {
        logger_.log(LogLevel::Info, "outputs_changed",
                    {{"heater", next.heater},
                     {"gas_valve", next.gas_valve},
                     {"pump", next.pump},
                     {"coolant", next.coolant}});
    }
}

void MonitorSystem::simulation_loop() {
    while (!store_.sleep_or_stop(config_.simulation_period)) {
        chamber_.step(config_.simulation_step_s, actuators_.readback(), actuators_.tripped());
    }
}

}  // namespace waferguard
