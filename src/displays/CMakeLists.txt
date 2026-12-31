# SPDX-License-Identifier: GPL-3.0-or-later
# displays: what the controller inside each display does with the signals it
# gets (docs/displays.md). No Qt, no simulator: only logic levels and bytes.
add_library(simc_displays
  src/Font5x8.cpp
  src/CharLcd.cpp
  src/OledPanel.cpp
  src/ColourPanel.cpp
  src/LedMatrix.cpp
  src/Display.cpp)
add_library(simc::displays ALIAS simc_displays)
target_include_directories(simc_displays PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(simc_displays PUBLIC simc::core)
set_target_properties(simc_displays PROPERTIES AUTOMOC OFF)
