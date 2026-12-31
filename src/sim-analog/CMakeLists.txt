# SPDX-License-Identifier: GPL-3.0-or-later
# sim-analog: runs ngspice through libngspice. The engine itself has no Qt;
# simc_sim_analog_qt adds the worker thread that talks to the UI.
add_library(simc_sim_analog
  src/SimulationResult.cpp
  src/NgspiceEngine.cpp
  src/McuCoSim.cpp
  src/Sensor.cpp
  src/BusModule.cpp
  src/SdCard.cpp)
add_library(simc::sim_analog ALIAS simc_sim_analog)
target_include_directories(simc_sim_analog PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(simc_sim_analog PUBLIC simc::core simc::mcu_api simc::displays PRIVATE PkgConfig::NGSPICE)
set_target_properties(simc_sim_analog PROPERTIES AUTOMOC OFF)
# Exposes the XSPICE event-node API of sharedspice.h (digital results).
target_compile_definitions(simc_sim_analog PRIVATE XSPICE SIMC_APP_ID="${SIMC_APP_ID}")

add_library(simc_sim_analog_qt
  src/SimulationRunner.cpp
  include/simc/sim/SimulationRunner.h)
add_library(simc::sim_analog_qt ALIAS simc_sim_analog_qt)
target_link_libraries(simc_sim_analog_qt PUBLIC simc::sim_analog Qt6::Core)
