#pragma once

#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>

#include "waferguard/types.hpp"

namespace waferguard {

using SteadyClock = std::chrono::steady_clock;

struct SensorEntry {
    SensorHealth health;
    SteadyClock::time_point updated;
    bool received = false;
};

struct Snapshot {
    std::array<SensorEntry, kSensorCount> sensors{};
    std::uint64_t version = 0;

    const SensorEntry& operator[](SensorId id) const { return sensors[index(id)]; }
};

// Shared state between the sensor threads (writers) and the control thread
// (reader). Snapshots are consistent copies, so no lock is held while deciding.
class StateStore {
public:
    void restart_clock();  // begin staleness timing for every sensor, drop old data
    void publish(SensorId id, const SensorHealth& health);
    void request_stop();

    Snapshot snapshot() const;
    // Waits for data newer than last_version, a stop request, or the timeout.
    Snapshot wait_for_update(std::uint64_t last_version, std::chrono::milliseconds timeout);
    // Interruptible sleep. Returns true if a stop was requested.
    bool sleep_or_stop(std::chrono::milliseconds duration);
    bool stop_requested() const;

private:
    mutable std::mutex mutex_;
    std::condition_variable updated_;
    std::condition_variable stopping_;
    Snapshot data_;
    bool stop_ = false;
};

}  // namespace waferguard
