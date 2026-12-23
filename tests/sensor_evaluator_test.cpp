#include <gtest/gtest.h>

#include <limits>

#include "waferguard/sensor_evaluator.hpp"

using namespace waferguard;

namespace {

// Feeds samples 0.5 s apart.
class Feed {
public:
    explicit Feed(SensorId id) : evaluator_(default_limits(id)) {}
    SensorHealth operator()(std::optional<double> value) {
        time_s_ += 0.5;
        return evaluator_.evaluate({value, time_s_});
    }

private:
    SensorEvaluator evaluator_;
    double time_s_ = 0.0;
};

}  // namespace

TEST(SensorEvaluator, NormalSampleIsOk) {
    Feed feed(SensorId::Temperature);
    const SensorHealth h = feed(350.0);
    EXPECT_EQ(h.severity, Severity::Ok);
    EXPECT_EQ(h.trusted_value, 350.0);
}

TEST(SensorEvaluator, WarningClearsOnlyBelowHysteresis) {
    Feed feed(SensorId::Temperature);
    EXPECT_EQ(feed(369.9).severity, Severity::Ok);
    EXPECT_EQ(feed(370.0).condition, Condition::HighWarning);
    EXPECT_EQ(feed(366.0).condition, Condition::HighWarning);
    EXPECT_EQ(feed(364.9).severity, Severity::Ok);
}

TEST(SensorEvaluator, CriticalNeedsConsecutiveSamples) {
    Feed feed(SensorId::Temperature);
    EXPECT_EQ(feed(400.0).severity, Severity::Warning);
    EXPECT_EQ(feed(401.0).severity, Severity::Warning);
    EXPECT_EQ(feed(399.0).severity, Severity::Warning);  // restarts the count
    EXPECT_EQ(feed(401.0).severity, Severity::Warning);
    EXPECT_EQ(feed(402.0).severity, Severity::Warning);
    EXPECT_EQ(feed(403.0).condition, Condition::HighCritical);
}

TEST(SensorEvaluator, SingleSpikeIsIgnored) {
    Feed feed(SensorId::Temperature);
    feed(350.0);
    const SensorHealth spike = feed(850.0);
    EXPECT_EQ(spike.condition, Condition::Spike);
    EXPECT_EQ(spike.trusted_value, 350.0);
    EXPECT_EQ(feed(350.5).severity, Severity::Ok);
}

TEST(SensorEvaluator, PersistentImplausibleValuesBecomeSensorFault) {
    Feed feed(SensorId::Temperature);
    feed(350.0);
    feed(850.0);
    feed(851.0);
    EXPECT_EQ(feed(852.0).condition, Condition::SensorFault);
}

TEST(SensorEvaluator, MissingSamplesBecomeSensorFaultThenRecover) {
    Feed feed(SensorId::Temperature);
    feed(350.0);
    EXPECT_EQ(feed(std::nullopt).condition, Condition::Invalid);
    EXPECT_EQ(feed(std::nullopt).severity, Severity::Warning);
    const SensorHealth fault = feed(std::nullopt);
    EXPECT_EQ(fault.severity, Severity::Critical);
    EXPECT_EQ(fault.condition, Condition::SensorFault);
    EXPECT_EQ(feed(351.0).severity, Severity::Ok);
}

TEST(SensorEvaluator, NonFiniteAndImpossibleValuesAreInvalid) {
    for (const double bad : {std::numeric_limits<double>::quiet_NaN(),
                             std::numeric_limits<double>::infinity(), -100.0, 5000.0}) {
        Feed feed(SensorId::Temperature);
        const SensorHealth h = feed(bad);
        EXPECT_EQ(h.condition, Condition::Invalid);
        EXPECT_FALSE(h.trusted_value.has_value());
    }
}

TEST(SensorEvaluator, FrozenOutputIsStuck) {
    Feed feed(SensorId::Temperature);
    for (int i = 0; i < 24; ++i) ASSERT_EQ(feed(350.0).severity, Severity::Ok) << i;
    const SensorHealth h = feed(350.0);
    EXPECT_EQ(h.condition, Condition::Stuck);
    EXPECT_EQ(h.severity, Severity::Critical);
}

TEST(SensorEvaluator, VibrationMayJumpAndReachCritical) {
    Feed feed(SensorId::Vibration);
    feed(1.0);
    feed(9.0);
    feed(9.1);
    EXPECT_EQ(feed(9.2).condition, Condition::HighCritical);
}
