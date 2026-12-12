cmake_minimum_required(VERSION 3.20)

project(ffb_firmware_stm32 C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

# -----------------------------------------------------------------------------
# Third-party HAL + CMSIS + TinyUSB (C11)
# -----------------------------------------------------------------------------
set(HAL_DIR     ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F3xx_HAL_Driver)
set(CMSIS_CORE  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/CMSIS/Core)
set(CMSIS_DEV   ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/CMSIS/Device/ST/STM32F3xx)
set(TINYUSB_DIR ${CMAKE_CURRENT_SOURCE_DIR}/Middlewares/tinyusb)

add_library(stm32_hal_tusb STATIC
  ${CMSIS_DEV}/Source/Templates/system_stm32f3xx.c

  ${HAL_DIR}/Src/stm32f3xx_hal.c
  ${HAL_DIR}/Src/stm32f3xx_hal_cortex.c
  ${HAL_DIR}/Src/stm32f3xx_hal_dma.c
  ${HAL_DIR}/Src/stm32f3xx_hal_flash.c
  ${HAL_DIR}/Src/stm32f3xx_hal_flash_ex.c
  ${HAL_DIR}/Src/stm32f3xx_hal_gpio.c
  ${HAL_DIR}/Src/stm32f3xx_hal_iwdg.c
  ${HAL_DIR}/Src/stm32f3xx_hal_pwr.c
  ${HAL_DIR}/Src/stm32f3xx_hal_pwr_ex.c
  ${HAL_DIR}/Src/stm32f3xx_hal_rcc.c
  ${HAL_DIR}/Src/stm32f3xx_hal_rcc_ex.c
  ${HAL_DIR}/Src/stm32f3xx_hal_tim.c
  ${HAL_DIR}/Src/stm32f3xx_hal_tim_ex.c
  ${HAL_DIR}/Src/stm32f3xx_hal_uart.c
  ${HAL_DIR}/Src/stm32f3xx_hal_uart_ex.c

  ${TINYUSB_DIR}/src/tusb.c
  ${TINYUSB_DIR}/src/common/tusb_fifo.c
  ${TINYUSB_DIR}/src/device/usbd.c
  ${TINYUSB_DIR}/src/class/hid/hid_device.c
  ${TINYUSB_DIR}/src/class/cdc/cdc_device.c
  ${TINYUSB_DIR}/src/portable/st/stm32_fsdev/dcd_stm32_fsdev.c
  ${TINYUSB_DIR}/src/portable/st/stm32_fsdev/fsdev_common.c
)

target_include_directories(stm32_hal_tusb PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/Core/Inc
  ${CMAKE_CURRENT_SOURCE_DIR}/App/config
  ${CMSIS_CORE}/CMSIS/Core/Include
  ${CMSIS_DEV}/Include
  ${HAL_DIR}/Inc
  ${HAL_DIR}/Inc/Legacy
  ${TINYUSB_DIR}/src
)

target_compile_definitions(stm32_hal_tusb PUBLIC
  STM32F303xC
  USE_HAL_DRIVER
  CFG_TUSB_MCU=OPT_MCU_STM32F3
)

set_target_properties(stm32_hal_tusb PROPERTIES
  C_EXTENSIONS ON
)

target_compile_options(stm32_hal_tusb PUBLIC
  -fno-strict-aliasing
)

target_compile_options(stm32_hal_tusb PRIVATE
  -Wall
  -Wextra
  -Wno-unused-parameter
)

# -----------------------------------------------------------------------------
# Main Firmware Executable
# -----------------------------------------------------------------------------
set(LINKER_SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/STM32F303VCTX_FLASH.ld)

add_executable(${PROJECT_NAME}.elf
  ${CMSIS_DEV}/Source/Templates/gcc/startup_stm32f303xc.s

  Core/Src/main.c
  Core/Src/stm32f3xx_it.c
  Core/Src/stm32f3xx_hal_msp.c
  Core/Src/syscalls.c

  App/usb/usb_descriptors.c
  App/usb/CdcUiBridge.cpp
  App/usb/HidFfbBridge.cpp
  App/drivers/BoardIo.cpp
  App/drivers/FlashStorage.cpp
  App/drivers/ODriveUartDriver.cpp
  App/WheelApp.cpp
  App/core/Axis.cpp
  App/core/BiquadFilter.cpp
  App/core/ButtonAggregator.cpp
  App/core/CommandRouter.cpp
  App/core/EffectsCalculator.cpp
  App/core/ODriveAscii.cpp
  App/core/PedalProcessor.cpp
  App/core/PidEffectPool.cpp
  App/core/HidPidParser.cpp
  App/core/SafetyFsm.cpp
)

target_include_directories(${PROJECT_NAME}.elf PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/App
  ${CMAKE_CURRENT_SOURCE_DIR}/App/config
  ${CMAKE_CURRENT_SOURCE_DIR}/App/interfaces
  ${CMAKE_CURRENT_SOURCE_DIR}/App/core
  ${CMAKE_CURRENT_SOURCE_DIR}/App/drivers
  ${CMAKE_CURRENT_SOURCE_DIR}/App/usb
)

target_compile_options(${PROJECT_NAME}.elf PRIVATE
  -Wall
  -Wextra
  $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
  $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>
  $<$<COMPILE_LANGUAGE:CXX>:-fno-threadsafe-statics>
  $<$<COMPILE_LANGUAGE:CXX>:-fno-use-cxa-atexit>
)

target_link_libraries(${PROJECT_NAME}.elf PRIVATE
  stm32_hal_tusb
  m
)

target_link_options(${PROJECT_NAME}.elf PRIVATE
  -T${LINKER_SCRIPT}
  -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.map,--cref
  -Wl,--print-memory-usage
)

set_target_properties(${PROJECT_NAME}.elf PROPERTIES
  LINK_DEPENDS ${LINKER_SCRIPT}
)

add_custom_command(TARGET ${PROJECT_NAME}.elf POST_BUILD
  COMMAND ${CMAKE_OBJCOPY} -O ihex   $<TARGET_FILE:${PROJECT_NAME}.elf> ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.hex
  COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${PROJECT_NAME}.elf> ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.bin
  COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${PROJECT_NAME}.elf>
  COMMENT "Generating HEX/BIN and checking memory usage"
)
