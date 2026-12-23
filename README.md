# WaferGuard

A C++17 simulator of a semiconductor process chamber with concurrent sensor
monitoring, threshold control, fault detection and a latching emergency stop.

**[Watch it in your browser](https://juileegiramkar.github.io/WaferGuard-/)**: recorded runs of
every fault scenario, played back.

It is a simulation for learning and demonstration. The physics is simplified and
the limits are illustrative, so it is not suitable for controlling real equipment.

## How it works

```
 sensor threads (3)          shared state          control thread
 temperature, pressure, -->  mutex + condition --> state machine, threshold --> actuators
 vibration                   variable              control, watchdog            + interlock
        ^                                                                           |
        +------------------------- chamber simulation thread <----------------------+
```

- **Control:** on/off with hysteresis. The heater holds 350 °C and the gas valve
  holds 100 mTorr. Coolant comes on at 370 °C.
- **States:** `IDLE`, `RUNNING`, `WARNING`, `EMERGENCY_STOP`.
- **Emergency stop:** heater and gas off, pump and coolant on. It latches: leaving
  it takes an explicit reset, which is refused while any sensor is critical.
- **Race safety:** each control decision and its actuator write happen under one
  lock, and the interlock refuses commands once tripped, so a control cycle in
  flight cannot turn the heater back on.
- **Logging:** one JSON object per line, with UTC timestamps.

| Fault | Detection | Result |
|---|---|---|
| Over limit | Above warning limit | Warning |
| Over critical limit | 3 samples in a row | Emergency stop |
| Single spike | Faster change than is plausible | Sample ignored, warning |
| Missing, NaN or impossible samples | 3 in a row | Emergency stop |
| Frozen sensor | 25 identical samples | Emergency stop |
| Hung sensor | No sample for 500 ms | Emergency stop |
| Stuck actuator | Readback differs for 3 cycles | Emergency stop |

| Sensor | Warning | Critical |
|---|---|---|
| Temperature | 370 °C | 400 °C |
| Pressure | 130 mTorr | 200 mTorr |
| Vibration | 3 mm/s | 6 mm/s |

## Build and test

Needs CMake 3.16+ and a C++17 compiler. GoogleTest is used if installed, and
otherwise downloaded by CMake.

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure --parallel 4
```

For a race check with GCC or Clang on Linux, configure with
`-DWAFERGUARD_SANITIZE=thread`.

## Run

```
./build/waferguard --scenario overheat --log overheat.jsonl
```

Scenarios: `normal`, `overheat`, `leak`, `vibration`, `sensor-dropout`,
`sensor-stuck`, `sensor-spikes`, `heater-stuck`, `manual-stop`. Use `--help` for all
options. The exit code is 3 when the run ends in an emergency stop.

## Layout

- `include/waferguard`, `src`: the library
- `app`: the command-line simulator
- `docs`: the playback page, with simulator output recorded in `runs.json`
- `tests`: unit, threaded system and end-to-end scenario tests
