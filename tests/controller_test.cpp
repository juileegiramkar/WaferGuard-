#include <gtest/gtest.h>

#include "waferguard/actuator_bank.hpp"
#include "waferguard/controller.hpp"

using namespace waferguard;

TEST(Controller, HeaterUsesHysteresis) {
    ThresholdController c;
    EXPECT_TRUE(c.update(345.0, 100.0).heater);
    EXPECT_TRUE(c.update(354.0, 100.0).heater);   // holds inside the band
    EXPECT_FALSE(c.update(355.0, 100.0).heater);
    EXPECT_FALSE(c.update(346.0, 100.0).heater);  // holds inside the band
    EXPECT_TRUE(c.update(345.0, 100.0).heater);
}

TEST(Controller, GasValveUsesHysteresis) {
    ThresholdController c;
    EXPECT_TRUE(c.update(350.0, 95.0).gas_valve);
    EXPECT_TRUE(c.update(350.0, 104.0).gas_valve);
    EXPECT_FALSE(c.update(350.0, 105.0).gas_valve);
    EXPECT_FALSE(c.update(350.0, 96.0).gas_valve);
}

TEST(Controller, CoolantRunsUntilSetpoint) {
    ThresholdController c;
    EXPECT_FALSE(c.update(369.0, 100.0).coolant);
    EXPECT_TRUE(c.update(370.0, 100.0).coolant);
    EXPECT_TRUE(c.update(351.0, 100.0).coolant);
    EXPECT_FALSE(c.update(350.0, 100.0).coolant);
}

TEST(Controller, MissingValuesRemoveHeatAndGas) {
    ThresholdController c;
    c.update(25.0, 20.0);
    const Outputs o = c.update(std::nullopt, std::nullopt);
    EXPECT_FALSE(o.heater);
    EXPECT_FALSE(o.gas_valve);
    EXPECT_TRUE(o.pump);
}

TEST(ActuatorBank, TripForcesSafeOutputsAndRefusesCommands) {
    ActuatorBank bank;
    ASSERT_TRUE(bank.apply({true, true, true, false}));
    bank.trip();
    EXPECT_EQ(bank.readback(), kSafeOutputs);
    EXPECT_FALSE(bank.apply({true, true, true, false}));
    EXPECT_EQ(bank.readback(), kSafeOutputs);
    bank.clear_trip();
    EXPECT_TRUE(bank.apply({true, false, true, false}));
}

TEST(ActuatorBank, TripOverridesStuckHeater) {
    ActuatorBank bank;
    bank.set_heater_stuck(true);
    EXPECT_NE(bank.readback(), bank.commanded());
    bank.trip();
    EXPECT_FALSE(bank.readback().heater);
}
