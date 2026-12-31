# SPDX-License-Identifier: GPL-3.0-or-later
# mcu: McuBackend interface, the AVR and STM32 backends (our own simulators,
# src/avr and src/stm32) and the ESP32 backend (QEMU in its own process).
add_library(simc_mcu_api INTERFACE)
add_library(simc::mcu_api ALIAS simc_mcu_api)
target_include_directories(simc_mcu_api INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${PROJECT_SOURCE_DIR}/src/core/include) # only for the header simc/core/Text.h

# What the simulators that run inside the app share.
add_library(simc_mcu_port src/PortBackend.cpp src/Firmware.cpp)
target_link_libraries(simc_mcu_port PUBLIC simc::mcu_api)
set_target_properties(simc_mcu_port PROPERTIES AUTOMOC OFF)

# The STM32 chips: src/stm32 behind the McuBackend interface.
add_library(simc_mcu_stm32 src/Stm32Backend.cpp)
add_library(simc::mcu_stm32 ALIAS simc_mcu_stm32)
target_link_libraries(simc_mcu_stm32 PUBLIC simc_mcu_port simc::stm32)
set_target_properties(simc_mcu_stm32 PROPERTIES AUTOMOC OFF)

# The AVR chips: src/avr behind the McuBackend interface.
add_library(simc_mcu_avr src/AvrBackend.cpp)
add_library(simc::mcu_avr ALIAS simc_mcu_avr)
target_link_libraries(simc_mcu_avr PUBLIC simc_mcu_port simc::avr)
set_target_properties(simc_mcu_avr PROPERTIES AUTOMOC OFF)

add_library(simc_mcu src/BackendFactory.cpp src/QemuBackend.cpp src/Esp32Image.cpp)
add_library(simc::mcu ALIAS simc_mcu)
target_link_libraries(simc_mcu PUBLIC simc::mcu_api simc::mcu_avr simc::mcu_stm32)
set_target_properties(simc_mcu PROPERTIES AUTOMOC OFF)
target_compile_definitions(simc_mcu PRIVATE SIMC_APP_ID="${SIMC_APP_ID}"
  SIMC_QEMU_ESP32_DIR="${SIMC_QEMU_ESP32_DIR}")
