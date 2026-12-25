# SPDX-License-Identifier: GPL-3.0-or-later
# modelgen: model parameters from points of the datasheet (telas/Imagem 6). No Qt.
add_library(simc_modelgen src/ModelGen.cpp src/DatasheetText.cpp)
add_library(simc::modelgen ALIAS simc_modelgen)
target_include_directories(simc_modelgen PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(simc_modelgen PUBLIC simc::core)
set_target_properties(simc_modelgen PROPERTIES AUTOMOC OFF POSITION_INDEPENDENT_CODE ON)
