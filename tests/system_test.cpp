#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <vector>

#include "waferguard/monitor_system.hpp"

using namespace waferguard;
using namespace std::chrono_literals;

namespace {

// Generous limit: these waits end as soon as the condition holds.
bool eventually(const std::function<bool()>& condition, std::chrono::seconds limit = 20s) {
    const auto deadline = SteadyClock::now() + limit;
    while (SteadyClock::now() < deadline) {
        if (condition()) return true;
        std::this_thread::sleep_for(2ms);
    }
    return condition();
}

// Wraps the simulated sensor so a test can make read() block or throw.
class TestSensor : public SimulatedSensor {
public:
    using SimulatedSensor::SimulatedSensor;

    Reading read() override {
        {
            std::unique_lock<std::mutex> lock(mutex_);
            released_.wait(lock, [&] { return !blocked_; });
        }
        if (throwing_) throw std::runtime_error("bus error");
        return SimulatedSensor::read();
    }
    void set_blocked(bool blocked) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            blocked_ = blocked;
        }
        released_.notify_all();
    }
    void set_throwing(bool throwing) { throwing_ = throwing; }

private:
    std::mutex mutex_;
    std::condition_variable released_;
    bool blocked_ = false;
    std::atomic<bool> throwing_{false};
};

class SystemTest : public ::testing::Test {
protected:
    void SetUp() override {
        std::vector<std::unique_ptr<Sensor>> sensors;
        for (const SensorId id : kAllSensors) {
            const auto seed = static_cast<std::uint32_t>(42 + index(id));
            auto sensor = std::make_unique<TestSensor>(id, chamber, seed);
            if (id == SensorId::Temperature) temperature = sensor.get();
            sensors.push_back(std::move(sensor));
        }
        system = std::make_unique<MonitorSystem>(chamber, actuators, logger, std::move(sensors));
    }
    void TearDown() override {
        temperature->set_blocked(false);
        system->stop();
    }
    void run_process() {
        system->start();
        ASSERT_TRUE(eventually([&] { return system->start_process(); }));
    }
    void expect_stop(const std::string& reason) {
        ASSERT_TRUE(eventually([&] { return system->state() == SystemState::EmergencyStop; }));
        EXPECT_EQ(system->stop_reason(), reason);
        EXPECT_EQ(actuators.readback(), kSafeOutputs);
    }

    Chamber chamber;
    ActuatorBank actuators;
    std::ostringstream log;
    Logger logger{log};
    TestSensor* temperature = nullptr;
    std::unique_ptr<MonitorSystem> system;
};

}  // namespace

TEST_F(SystemTest, NormalRunReachesSetpoints) {
    run_process();
    EXPECT_TRUE(eventually([&] {
        const ChamberState s = chamber.state();
        return s.temperature_c > 340.0 && s.pressure_mtorr > 90.0;
    }));
    EXPECT_EQ(system->state(), SystemState::Running);
    system->stop();
    EXPECT_EQ(system->state(), SystemState::Idle);
    EXPECT_EQ(actuators.readback(), kIdleOutputs);
}

TEST_F(SystemTest, ProcessCannotStartWithoutSensorData) {
    EXPECT_FALSE(system->start_process());
    EXPECT_EQ(actuators.readback(), kIdleOutputs);
}

TEST_F(SystemTest, OverheatWarnsThenStops) {
    run_process();
    chamber.set_disturbance({12.0, 0.0, 0.0});
    expect_stop("temperature:high_critical");
    // The fault is still present, but the interlock has cut its power.
    EXPECT_TRUE(eventually([&] { return chamber.state().temperature_c < 200.0; }));
    system->stop();
    const std::string text = log.str();
    const auto warning = text.find("\"condition\":\"high_warning\"");
    const auto stop = text.find("\"event\":\"emergency_stop\"");
    ASSERT_NE(warning, std::string::npos);
    ASSERT_NE(stop, std::string::npos);
    EXPECT_LT(warning, stop);
}

TEST_F(SystemTest, LeakStops) {
    run_process();
    chamber.set_disturbance({0.0, 20.0, 0.0});
    expect_stop("pressure:high_critical");
}

TEST_F(SystemTest, SensorDropoutStops) {
    run_process();
    temperature->inject(SensorFaultMode::Dropout);
    expect_stop("temperature:sensor_fault");
}

TEST_F(SystemTest, ThrowingSensorStops) {
    run_process();
    temperature->set_throwing(true);
    expect_stop("temperature:sensor_fault");
}

TEST_F(SystemTest, HungSensorIsCaughtByWatchdog) {
    run_process();
    temperature->set_blocked(true);
    expect_stop("temperature:stale");
}

TEST_F(SystemTest, StuckHeaterStopsAndLosesPower) {
    run_process();
    actuators.set_heater_stuck(false);  // relay will not close although heat is commanded
    expect_stop("actuator:readback_mismatch");
}

TEST_F(SystemTest, StopLatchesUntilResetAndResetNeedsHealthySensors) {
    run_process();
    temperature->inject(SensorFaultMode::Dropout);
    expect_stop("temperature:sensor_fault");
    EXPECT_FALSE(system->reset());
    EXPECT_FALSE(system->start_process());

    temperature->inject(SensorFaultMode::None);
    ASSERT_TRUE(eventually([&] {
        return system->snapshot()[SensorId::Temperature].health.severity == Severity::Ok;
    }));
    EXPECT_EQ(system->state(), SystemState::EmergencyStop);  // recovery alone does not restart

    EXPECT_TRUE(eventually([&] { return system->reset(); }));
    EXPECT_EQ(system->state(), SystemState::Idle);
    EXPECT_TRUE(eventually([&] { return system->start_process(); }));
}

TEST_F(SystemTest, ConcurrentStopsKeepOneReasonAndNeverReenableOutputs) {
    run_process();
    std::vector<std::thread> threads;
    for (int i = 0; i < 8; ++i) {
        threads.emplace_back([&, i] { system->emergency_stop("operator" + std::to_string(i)); });
    }
    for (auto& t : threads) t.join();
    const std::string reason = system->stop_reason();
    for (int i = 0; i < 50; ++i) {
        ASSERT_EQ(actuators.readback(), kSafeOutputs);
        std::this_thread::sleep_for(2ms);
    }
    EXPECT_EQ(system->stop_reason(), reason);
    system->stop();
    const std::string text = log.str();
    const std::string event = "\"event\":\"emergency_stop\"";
    const auto first = text.find(event);
    ASSERT_NE(first, std::string::npos);
    EXPECT_EQ(text.find(event, first + 1), std::string::npos);
}

TEST_F(SystemTest, CanRestartAfterStop) {
    run_process();
    system->stop();
    run_process();
    EXPECT_NE(system->state(), SystemState::EmergencyStop);
}

TEST(MonitorSystem, RejectsIncompleteSensorSet) {
    Chamber chamber;
    ActuatorBank actuators;
    std::ostringstream out;
    Logger logger(out);
    EXPECT_THROW(MonitorSystem(chamber, actuators, logger, {}), std::invalid_argument);
}
