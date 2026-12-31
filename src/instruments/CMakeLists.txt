# SPDX-License-Identifier: GPL-3.0-or-later
# instruments: meters placed in the circuit, their wiring rules
# (telas/Imagem 2) and oscilloscope measurements. No Qt.
add_library(simc_instruments src/InstrumentEngine.cpp src/Multimeter.cpp src/Scope.cpp src/Limits.cpp src/SerialText.cpp)
add_library(simc::instruments ALIAS simc_instruments)
target_include_directories(simc_instruments PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(simc_instruments PUBLIC simc::core simc::sim_analog)
set_target_properties(simc_instruments PROPERTIES AUTOMOC OFF)
