# SPDX-License-Identifier: GPL-3.0-or-later
# pcb: the printed circuit board: footprints, board model, connections,
# checks, copper fill and the files for the factory. No Qt.
pkg_check_modules(POLYCLIPPING IMPORTED_TARGET polyclipping)
if(NOT POLYCLIPPING_FOUND)
  message(FATAL_ERROR "polyclipping not found. Install it with: make deps "
                      "(or: sudo apt install libpolyclipping-dev)")
endif()
add_library(simc_pcb
  src/Geometry.cpp
  src/Footprint.cpp
  src/FootprintChoice.cpp
  src/FootprintPlan.cpp
  src/KicadFootprint.cpp
  src/Board.cpp
  src/BoardSync.cpp
  src/Placement.cpp
  src/AutoRouter.cpp
  src/BoardCheck.cpp
  src/BoardShape.cpp
  src/Sketch.cpp
  src/CopperFill.cpp
  src/CurrentWidth.cpp
  src/StrokeFont.cpp
  src/Gerber.cpp
  src/Milling.cpp
  src/Solid.cpp
  src/Model3D.cpp)
add_library(simc::pcb ALIAS simc_pcb)
target_include_directories(simc_pcb PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(simc_pcb PUBLIC simc::core PRIVATE PkgConfig::POLYCLIPPING)
set_target_properties(simc_pcb PROPERTIES AUTOMOC OFF)
