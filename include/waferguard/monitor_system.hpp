#pragma once

#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "waferguard/actuator_bank.hpp"
#include "waferguard/chamber.hpp"
#include "waferguard/controller.hpp"
#include "waferguard/logger.hpp"
#include "waferguard/sensor.hpp"
#include "waferguard/state_store.hpp"

namespace waferguard {

struct SystemConfig {
    std::chrono::milliseconds sample_period{10};
    std::chrono::milliseconds control_timeout{20};
    std::chrono::milliseconds stale_after{500};
    std::chrono::milliseconds simulation_period{5};
    double simulation_step_s = 0.25;  // process time per simulation period
    int actuator_mismatch_cycles = 3;
    ControlSettings control;
};

// Runs one thread per sensor, one control thread and one chamber simulation
// thread. start() and stop() belong to the owning thread; every other member
// may be called from any thread.
class MonitorSystem {
public:
    // Needs exactly one sensor per SensorId, else throws std::invalid_argument.
    MonitorSystem(Chamber& chamber, ActuatorBank& actuators, Logger& logger,
                  std::vector<std::unique_ptr<Sensor>> sensors, SystemConfig config = {});
    ~MonitorSystem();
    MonitorSystem(const MonitorSystem&) = delete;
    MonitorSystem& operator=(const MonitorSystem&) = delete;

    void start();  // begin monitoring, in Idle
    void stop();   // join all threads and leave safe or idle outputs

    // Idle -> Running. Refused unless every sensor is reporting Ok.
    bool start_process();
    // Latches safe outputs. The first reason is kept.
    void emergency_stop(const std::string& reason);
    // EmergencyStop -> Idle. Refused while any sensor is critical or stale.
    bool reset();

    SystemState state() const;
    std::string stop_reason() const;
    Snapshot snapshot() const { return store_.snapshot(); }

private:
    void sensor_loop(Sensor& sensor);
    void control_loop();
    void simulation_loop();
    void control_cycle(const Snapshot& snapshot);

    SensorHealth effective_health(const SensorEntry& entry) const;
    void set_state_locked(SystemState next);
    void emergency_stop_locked(const std::string& reason);

    Chamber& chamber_;
    ActuatorBank& actuators_;
    Logger& logger_;
    std::vector<std::unique_ptr<Sensor>> sensors_;
    SystemConfig config_;
    StateStore store_;

    // Guards the state machine and controller. Decisions and the resulting
    // actuator writes happen under it, so an emergency stop cannot be undone by
    // a control cycle already in flight. Lock order: mutex_, then the store,
    // actuator or logger mutex.
    mutable std::mutex mutex_;
    ThresholdController controller_;
    SystemState state_ = SystemState::Idle;
    std::string stop_reason_;
    int mismatch_count_ = 0;

    std::vector<std::thread> threads_;
};

}  // namespace waferguard
