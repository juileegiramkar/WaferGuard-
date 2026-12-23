#include <charconv>
#include <chrono>
#include <cstdint>
#include <exception>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "waferguard/monitor_system.hpp"

using namespace waferguard;
using namespace std::chrono_literals;

namespace {

struct Rig {
    Chamber& chamber;
    ActuatorBank& actuators;
    SimulatedSensor& temperature;
    MonitorSystem& system;
};

const std::map<std::string, std::function<void(Rig&)>>& scenarios() {
    static const std::map<std::string, std::function<void(Rig&)>> all{
        {"normal", [](Rig&) {}},
        {"overheat", [](Rig& r) { r.chamber.set_disturbance({12.0, 0.0, 0.0}); }},
        {"leak", [](Rig& r) { r.chamber.set_disturbance({0.0, 20.0, 0.0}); }},
        {"vibration", [](Rig& r) { r.chamber.set_disturbance({0.0, 0.0, 8.0}); }},
        {"sensor-dropout", [](Rig& r) { r.temperature.inject(SensorFaultMode::Dropout); }},
        {"sensor-stuck", [](Rig& r) { r.temperature.inject(SensorFaultMode::Stuck); }},
        {"sensor-spikes", [](Rig& r) { r.temperature.inject(SensorFaultMode::Spikes); }},
        {"heater-stuck", [](Rig& r) { r.actuators.set_heater_stuck(true); }},
        {"manual-stop", [](Rig& r) { r.system.emergency_stop("operator"); }},
    };
    return all;
}

void print_usage(std::ostream& out) {
    out << "Usage: waferguard [--scenario NAME] [--duration SECONDS] [--inject-at SECONDS]\n"
           "                  [--seed N] [--log FILE]\n\n"
           "Times are real seconds; the process runs about 50x faster.\n"
           "Scenarios:";
    for (const auto& entry : scenarios()) out << ' ' << entry.first;
    out << "\n\nExit codes: 0 finished, 1 error, 2 bad arguments, 3 emergency stop\n";
}

struct Options {
    std::string scenario = "normal";
    double duration_s = 10.0;
    double inject_at_s = 6.0;
    std::uint32_t seed = 42;
    std::string log_path = "waferguard.jsonl";
    bool help = false;
};

double parse_seconds(const std::string& text) {
    std::istringstream in(text);
    double value = 0.0;
    if (!(in >> value) || !in.eof() || !(value >= 0.0 && value <= 86400.0)) {
        throw std::invalid_argument("expected 0 to 86400 seconds, got '" + text + "'");
    }
    return value;
}

std::uint32_t parse_seed(const std::string& text) {
    std::uint32_t value = 0;
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end) {
        throw std::invalid_argument("expected a seed from 0 to 4294967295, got '" + text + "'");
    }
    return value;
}

Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            o.help = true;
            return o;
        }
        if (i + 1 >= argc) throw std::invalid_argument("unknown option or missing value: " + arg);
        const std::string value = argv[++i];
        if (arg == "--scenario") {
            if (scenarios().count(value) == 0) {
                throw std::invalid_argument("unknown scenario '" + value + "'");
            }
            o.scenario = value;
        } else if (arg == "--duration") {
            o.duration_s = parse_seconds(value);
        } else if (arg == "--inject-at") {
            o.inject_at_s = parse_seconds(value);
        } else if (arg == "--seed") {
            o.seed = parse_seed(value);
        } else if (arg == "--log") {
            o.log_path = value;
        } else {
            throw std::invalid_argument("unknown option " + arg);
        }
    }
    return o;
}

int run(const Options& options) {
    std::ofstream log_file(options.log_path);
    if (!log_file) throw std::runtime_error("cannot open log file " + options.log_path);

    Logger logger(log_file);
    Chamber chamber;
    ActuatorBank actuators;
    std::vector<std::unique_ptr<Sensor>> sensors;
    auto temperature =
        std::make_unique<SimulatedSensor>(SensorId::Temperature, chamber, options.seed);
    SimulatedSensor& temperature_ref = *temperature;
    sensors.push_back(std::move(temperature));
    sensors.push_back(
        std::make_unique<SimulatedSensor>(SensorId::Pressure, chamber, options.seed + 1));
    sensors.push_back(
        std::make_unique<SimulatedSensor>(SensorId::Vibration, chamber, options.seed + 2));
    MonitorSystem system(chamber, actuators, logger, std::move(sensors));
    Rig rig{chamber, actuators, temperature_ref, system};

    const auto begin = SteadyClock::now();
    const auto elapsed = [&] {
        return std::chrono::duration<double>(SteadyClock::now() - begin).count();
    };
    system.start();
    while (!system.start_process()) {
        if (elapsed() > 2.0) throw std::runtime_error("sensors did not become ready");
        std::this_thread::sleep_for(20ms);
    }

    std::cout << "scenario=" << options.scenario << '\n';
    bool injected = false;
    double next_print = 0.0;
    while (elapsed() < options.duration_s) {
        if (!injected && elapsed() >= options.inject_at_s) {
            injected = true;
            if (options.scenario != "normal") std::cout << "-- injecting fault --\n";
            scenarios().at(options.scenario)(rig);
        }
        if (elapsed() >= next_print) {
            next_print += 0.5;
            const ChamberState c = chamber.state();
            const Outputs o = actuators.readback();
            std::cout << "t=" << static_cast<int>(c.time_s) << "s temp=" << c.temperature_c
                      << "C pressure=" << c.pressure_mtorr << "mTorr vibration=" << c.vibration_mm_s
                      << "mm/s heater=" << o.heater << " gas=" << o.gas_valve
                      << " coolant=" << o.coolant << " state=" << to_string(system.state()) << '\n';
        }
        std::this_thread::sleep_for(10ms);
    }

    const SystemState final_state = system.state();
    const std::string reason = system.stop_reason();
    system.stop();
    std::cout << "final_state=" << to_string(final_state);
    if (!reason.empty()) std::cout << " reason=" << reason;
    std::cout << '\n';
    return final_state == SystemState::EmergencyStop ? 3 : 0;
}

}  // namespace

int main(int argc, char** argv) {
    Options options;
    try {
        options = parse(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n\n";
        print_usage(std::cerr);
        return 2;
    }
    if (options.help) {
        print_usage(std::cout);
        return 0;
    }
    try {
        return run(options);
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 1;
    }
}
