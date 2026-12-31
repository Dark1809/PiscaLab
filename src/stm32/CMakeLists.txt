# SPDX-License-Identifier: GPL-3.0-or-later
# stm32: our own simulator of the STM32 microcontrollers (docs/stm32.md). No
# Qt, no third-party code, and it does not know the rest of the app.
add_library(simc_stm32
  src/Analog.cpp
  src/ChipData.cpp
  src/Cpu.cpp
  src/Dma.cpp
  src/Exceptions.cpp
  src/Gpio.cpp
  src/I2c.cpp
  src/Machine.cpp
  src/Serial.cpp
  src/System.cpp
  src/Timers.cpp)
add_library(simc::stm32 ALIAS simc_stm32)
target_include_directories(simc_stm32 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(simc_stm32 PRIVATE cxx_std_20) # <bit>
set_target_properties(simc_stm32 PROPERTIES AUTOMOC OFF)
