# SPDX-License-Identifier: GPL-3.0-or-later
# importer: reads the user's .model / .subckt files and checks the pins
# (telas/Imagem 5). No Qt.
add_library(simc_importer src/Importer.cpp)
add_library(simc::importer ALIAS simc_importer)
target_include_directories(simc_importer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(simc_importer PUBLIC simc::core simc::sim_analog)
set_target_properties(simc_importer PROPERTIES AUTOMOC OFF POSITION_INDEPENDENT_CODE ON)
