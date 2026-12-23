find_package(GTest QUIET)
if(NOT GTest_FOUND)
  include(FetchContent)
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.15.2)
  FetchContent_MakeAvailable(googletest)
  if(NOT TARGET GTest::gtest_main)
    add_library(GTest::gtest_main ALIAS gtest_main)
  endif()
endif()

include(GoogleTest)
add_executable(waferguard_tests
  controller_test.cpp
  logger_test.cpp
  sensor_evaluator_test.cpp
  simulation_test.cpp
  system_test.cpp)
target_link_libraries(waferguard_tests PRIVATE waferguard_core GTest::gtest_main)
gtest_discover_tests(waferguard_tests PROPERTIES TIMEOUT 60)

# End-to-end runs of the command-line simulator.
function(add_scenario name expected)
  add_test(NAME scenario.${name}
    COMMAND waferguard --scenario ${name} --log ${CMAKE_CURRENT_BINARY_DIR}/${name}.jsonl)
  set_tests_properties(scenario.${name} PROPERTIES
    PASS_REGULAR_EXPRESSION "${expected}" TIMEOUT 60)
endfunction()

add_scenario(normal "final_state=RUNNING")
add_scenario(overheat "final_state=EMERGENCY_STOP reason=temperature:high_critical")
add_scenario(leak "final_state=EMERGENCY_STOP reason=pressure:high_critical")
add_scenario(vibration "final_state=EMERGENCY_STOP reason=vibration:high_critical")
add_scenario(sensor-dropout "final_state=EMERGENCY_STOP reason=temperature:sensor_fault")
add_scenario(sensor-stuck "final_state=EMERGENCY_STOP reason=temperature:stuck")
add_scenario(sensor-spikes "final_state=(RUNNING|WARNING)")
add_scenario(heater-stuck "final_state=EMERGENCY_STOP reason=actuator:readback_mismatch")
add_scenario(manual-stop "final_state=EMERGENCY_STOP reason=operator")
