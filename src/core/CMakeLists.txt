# SPDX-License-Identifier: GPL-3.0-or-later
# core: circuit model, netlist, units. Must not depend on Qt.
add_library(simc_core
  src/Units.cpp
  src/Component.cpp
  src/Passives.cpp
  src/Sources.cpp
  src/SignalWave.cpp
  src/Circuit.cpp
  src/Netlist.cpp
  src/ComponentFactory.cpp
  src/Schematic.cpp
  src/Sheet.cpp
  src/Logic.cpp
  src/Digital.cpp
  src/LogicBlocks.cpp
  src/Meters.cpp
  src/Semiconductors.cpp
  src/GenericParts.cpp
  src/Displays.cpp
  src/Connectors.cpp
  src/CardDisk.cpp
  src/Modules.cpp
  src/DeviceCurves.cpp
  src/MonteCarlo.cpp
  src/BoxPart.cpp
  src/AvrClock.cpp)
add_library(simc::core ALIAS simc_core)
target_include_directories(simc_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
set_target_properties(simc_core PROPERTIES AUTOMOC OFF POSITION_INDEPENDENT_CODE ON)
