# SPDX-License-Identifier: GPL-3.0-or-later
# sim-digital: "fast" event-driven logic simulator (no Qt).
add_library(simc_sim_digital src/EventSimulator.cpp)
add_library(simc::sim_digital ALIAS simc_sim_digital)
target_include_directories(simc_sim_digital PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(simc_sim_digital PUBLIC simc::core simc::sim_analog)
set_target_properties(simc_sim_digital PROPERTIES AUTOMOC OFF)
