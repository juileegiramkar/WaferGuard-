#include "waferguard/state_store.hpp"

namespace waferguard {

void StateStore::restart_clock() {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto now = SteadyClock::now();
    for (SensorEntry& entry : data_.sensors) entry = SensorEntry{{}, now, false};
    stop_ = false;
}

void StateStore::publish(SensorId id, const SensorHealth& health) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        data_.sensors[index(id)] = {health, SteadyClock::now(), true};
        ++data_.version;
    }
    updated_.notify_one();
}

void StateStore::request_stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    updated_.notify_all();
    stopping_.notify_all();
}

Snapshot StateStore::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_;
}

Snapshot StateStore::wait_for_update(std::uint64_t last_version,
                                     std::chrono::milliseconds timeout) {
    std::unique_lock<std::mutex> lock(mutex_);
    updated_.wait_for(lock, timeout, [&] { return stop_ || data_.version != last_version; });
    return data_;
}

bool StateStore::sleep_or_stop(std::chrono::milliseconds duration) {
    std::unique_lock<std::mutex> lock(mutex_);
    return stopping_.wait_for(lock, duration, [&] { return stop_; });
}

bool StateStore::stop_requested() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return stop_;
}

}  // namespace waferguard
