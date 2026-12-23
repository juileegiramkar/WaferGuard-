#include <gtest/gtest.h>

#include "waferguard/controller.hpp"
#include "waferguard/sensor.hpp"

using namespace waferguard;

// Closed loop without threads: deterministic check of the control design.
TEST(Simulation, ControllerReachesAndHoldsSetpoints) {
    Chamber chamber;
    ThresholdController controller;
    for (int i = 0; i < 4000; ++i) {
        const ChamberState s = chamber.state();
        chamber.step(0.25, controller.update(s.temperature_c, s.pressure_mtorr));
        if (i > 1000) {
            ASSERT_NEAR(s.temperature_c, 350.0, 10.0);
            ASSERT_NEAR(s.pressure_mtorr, 100.0, 10.0);
        }
    }
}

TEST(Simulation, SafeOutputsCoolAndEvacuate) {
    Chamber chamber({0.0, 400.0, 200.0, 1.0});
    for (int i = 0; i < 4000; ++i) chamber.step(0.25, kSafeOutputs);
    EXPECT_LT(chamber.state().temperature_c, 50.0);
    EXPECT_LT(chamber.state().pressure_mtorr, 1.0);
}

TEST(SimulatedSensor, SameSeedGivesSameReadings) {
    Chamber chamber;
    SimulatedSensor a(SensorId::Temperature, chamber, 7);
    SimulatedSensor b(SensorId::Temperature, chamber, 7);
    for (int i = 0; i < 20; ++i) EXPECT_EQ(a.read().value, b.read().value);
}

TEST(SimulatedSensor, InjectedFaults) {
    Chamber chamber;
    SimulatedSensor s(SensorId::Temperature, chamber, 7);
    const Reading good = s.read();
    EXPECT_NEAR(good.value.value(), 25.0, 3.0);
    s.inject(SensorFaultMode::Stuck);
    EXPECT_EQ(s.read().value, good.value);
    s.inject(SensorFaultMode::Dropout);
    EXPECT_FALSE(s.read().value.has_value());
    s.inject(SensorFaultMode::None);
    EXPECT_NE(s.read().value, good.value);
}
