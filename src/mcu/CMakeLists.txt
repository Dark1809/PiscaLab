# SPDX-License-Identifier: GPL-3.0-or-later
# mcu: McuBackend interface, the ESP32 backend (QEMU in its own process)
# and, when simavr is available, SimavrBackend.
add_library(simc_mcu_api INTERFACE)
add_library(simc::mcu_api ALIAS simc_mcu_api)
target_include_directories(simc_mcu_api INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${PROJECT_SOURCE_DIR}/src/core/include) # only for the header simc/core/Text.h

if(SIMC_HAVE_SIMAVR)
  add_library(simc_mcu_simavr src/SimavrBackend.cpp)
  add_library(simc::mcu_simavr ALIAS simc_mcu_simavr)
  target_link_libraries(simc_mcu_simavr PUBLIC simc::mcu_api PRIVATE ${SIMAVR_LIBRARY} ${ELF_LIBRARY})
  target_include_directories(simc_mcu_simavr PRIVATE ${SIMAVR_INCLUDE_DIR} ${SIMAVR_INCLUDE_DIR}/simavr)
  set_target_properties(simc_mcu_simavr PROPERTIES AUTOMOC OFF)
  # simavr headers use C constructs that -Wpedantic complains about.
  target_compile_options(simc_mcu_simavr PRIVATE -Wno-pedantic)
endif()

add_library(simc_mcu src/BackendFactory.cpp src/QemuBackend.cpp src/Esp32Image.cpp)
add_library(simc::mcu ALIAS simc_mcu)
target_link_libraries(simc_mcu PUBLIC simc::mcu_api)
set_target_properties(simc_mcu PROPERTIES AUTOMOC OFF)
target_compile_definitions(simc_mcu PRIVATE SIMC_APP_ID="${SIMC_APP_ID}"
  SIMC_QEMU_ESP32_DIR="${SIMC_QEMU_ESP32_DIR}")
if(SIMC_HAVE_SIMAVR)
  target_link_libraries(simc_mcu PUBLIC simc::mcu_simavr)
  target_compile_definitions(simc_mcu PRIVATE SIMC_HAVE_SIMAVR=1)
endif()
