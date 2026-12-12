cmake_minimum_required(VERSION 3.20)

project(ffb_core_tests CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()

set(APP_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../App)

add_library(ffb_core STATIC
  ${APP_DIR}/core/Axis.cpp
  ${APP_DIR}/core/BiquadFilter.cpp
  ${APP_DIR}/core/ButtonAggregator.cpp
  ${APP_DIR}/core/CommandRouter.cpp
  ${APP_DIR}/core/EffectsCalculator.cpp
  ${APP_DIR}/core/ODriveAscii.cpp
  ${APP_DIR}/core/PedalProcessor.cpp
  ${APP_DIR}/core/PidEffectPool.cpp
  ${APP_DIR}/core/HidPidParser.cpp
  ${APP_DIR}/core/SafetyFsm.cpp
)

target_include_directories(ffb_core PUBLIC
  ${APP_DIR}/config
  ${APP_DIR}/interfaces
  ${APP_DIR}/core
)

target_compile_options(ffb_core PRIVATE
  -Wall
  -Wextra
  -Wpedantic
  -Werror
  -fno-exceptions
  -fno-rtti
)

function(add_ffb_test name source_file)
  add_executable(${name} ${source_file})
  target_link_libraries(${name} PRIVATE ffb_core m)
  target_compile_options(${name} PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
    -fno-exceptions
    -fno-rtti
  )
  add_test(NAME ${name} COMMAND ${name})
endfunction()

add_ffb_test(test_smoke             test_smoke.cpp)
add_ffb_test(test_config_ringbuffer test_config_ringbuffer.cpp)
add_ffb_test(test_odrive_ascii      test_odrive_ascii.cpp)
add_ffb_test(test_biquad_axis       test_biquad_axis.cpp)
add_ffb_test(test_pedals_buttons    test_pedals_buttons.cpp)
add_ffb_test(test_safety_fsm        test_safety_fsm.cpp)
add_ffb_test(test_ffb_effects       test_ffb_effects.cpp)
add_ffb_test(test_hid_pid_parser    test_hid_pid_parser.cpp)
add_ffb_test(test_command_router    test_command_router.cpp)
add_ffb_test(test_closed_loop_m5    test_closed_loop_m5.cpp)
