# SPDX-License-Identifier: GPL-3.0-or-later
# avr: our own simulator of the AVR microcontrollers (docs/avr.md). No Qt,
# no third-party code, and it does not know the rest of the app.
# It also builds alone, from this folder (README.md).
cmake_minimum_required(VERSION 3.16)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(simulador_avr LANGUAGES CXX)
  if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
  endif()
  set(SIMC_AVR_ALONE ON)
endif()

add_library(simc_avr
  src/ChipData.cpp
  src/Cpu.cpp
  src/Machine.cpp
  src/Timers.cpp
  src/PinInterrupts.cpp
  src/Serial.cpp
  src/Analog.cpp
  src/System.cpp)
add_library(simc::avr ALIAS simc_avr)
target_include_directories(simc_avr PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(simc_avr PUBLIC cxx_std_17)
set_target_properties(simc_avr PROPERTIES AUTOMOC OFF)

if(SIMC_AVR_ALONE)
  add_executable(rodar exemplos/rodar.cpp)
  target_link_libraries(rodar PRIVATE simc::avr)
endif()
