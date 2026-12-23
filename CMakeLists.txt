cmake_minimum_required(VERSION 3.16)
project(WaferGuard VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(WAFERGUARD_BUILD_TESTS "Build unit and scenario tests" ON)
set(WAFERGUARD_SANITIZE "" CACHE STRING "Sanitizers to enable, e.g. thread or address,undefined")

if(WAFERGUARD_SANITIZE)
  add_compile_options(-fsanitize=${WAFERGUARD_SANITIZE} -fno-omit-frame-pointer -g)
  add_link_options(-fsanitize=${WAFERGUARD_SANITIZE})
endif()

find_package(Threads REQUIRED)

add_library(waferguard_core
  src/actuator_bank.cpp
  src/chamber.cpp
  src/controller.cpp
  src/logger.cpp
  src/monitor_system.cpp
  src/sensor.cpp
  src/sensor_evaluator.cpp
  src/state_store.cpp)
target_include_directories(waferguard_core PUBLIC include)
target_link_libraries(waferguard_core PUBLIC Threads::Threads)
if(MSVC)
  target_compile_options(waferguard_core PRIVATE /W4)
else()
  target_compile_options(waferguard_core PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
endif()

add_executable(waferguard app/main.cpp)
target_link_libraries(waferguard PRIVATE waferguard_core)

if(WAFERGUARD_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
