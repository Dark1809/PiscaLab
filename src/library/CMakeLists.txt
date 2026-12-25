# SPDX-License-Identifier: GPL-3.0-or-later
# library: component libraries in layers (telas/Imagem 7), the on-disk
# format (componente.toml) and .zip packages. No Qt.
pkg_check_modules(TOMLPP REQUIRED IMPORTED_TARGET tomlplusplus)
pkg_check_modules(LIBZIP REQUIRED IMPORTED_TARGET libzip)
add_library(simc_library src/Library.cpp src/Zip.cpp)
add_library(simc::library ALIAS simc_library)
target_include_directories(simc_library PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(simc_library PUBLIC simc::core PRIVATE PkgConfig::TOMLPP PkgConfig::LIBZIP)
target_compile_definitions(simc_library PRIVATE
  SIMC_APP_ID="${SIMC_APP_ID}"
  SIMC_SOURCE_DATA_DIR="${PROJECT_SOURCE_DIR}/data"
  SIMC_INSTALL_DATA_DIR="${CMAKE_INSTALL_FULL_DATADIR}")
set_target_properties(simc_library PROPERTIES AUTOMOC OFF)
