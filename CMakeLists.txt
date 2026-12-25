# SPDX-License-Identifier: GPL-3.0-or-later
# This file is part of PiscaLab. See LICENSE for details.
cmake_minimum_required(VERSION 3.21)
project(PiscaLab VERSION 0.1.0 LANGUAGES CXX)

# Page of the project on GitHub, without "/" at the end, for example
# "https://github.com/someone/PiscaLab". It is where "Relatar um defeito" opens
# the form and where the program looks for new releases. Empty: the window only
# saves the package, and there is no notice of new versions.
set(SIMC_REPOSITORY "https://github.com/Dark1809/PiscaLab")

# Identifier used for install paths:
#   /usr/share/<APP_ID>/biblioteca-basica  and  ~/.local/share/<APP_ID>/
set(SIMC_APP_ID "simcircuito" CACHE STRING "Application id used in install and data paths")

option(SIMC_BUILD_UI "Build the Qt desktop application" ON)
option(SIMC_BUILD_TESTS "Build the automated tests" ON)
set(SIMC_WITH_SIMAVR "AUTO" CACHE STRING "Build the simavr MCU backend (ON, OFF, AUTO)")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

include(GNUInstallDirs)

# Every program (the app and the tests) ends up in build/bin.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)

# --- Dependencies ---------------------------------------------------------
find_package(PkgConfig REQUIRED)
pkg_check_modules(NGSPICE REQUIRED IMPORTED_TARGET ngspice)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Network Widgets)
# Turns the translations (data/idiomas/*.ts) into the files the app reads.
if(SIMC_BUILD_UI)
  find_package(Qt6LinguistTools QUIET)
  if(NOT Qt6LinguistTools_FOUND)
    message(FATAL_ERROR "Qt Linguist tools not found. Install them with: make deps "
                        "(or: sudo apt install qt6-tools-dev qt6-tools-dev-tools qt6-l10n-tools)")
  endif()
endif()
set(CMAKE_AUTOMOC ON)

# Reads datasheets in PDF (only the desktop application needs it).
if(SIMC_BUILD_UI)
  pkg_check_modules(POPPLER_QT6 IMPORTED_TARGET poppler-qt6)
  if(NOT POPPLER_QT6_FOUND)
    message(FATAL_ERROR "poppler-qt6 not found. Install it with: make deps "
                        "(or: sudo apt install libpoppler-qt6-dev)")
  endif()
endif()

set(SIMC_HAVE_SIMAVR OFF)
if(NOT SIMC_WITH_SIMAVR STREQUAL "OFF")
  find_path(SIMAVR_INCLUDE_DIR simavr/sim_avr.h)
  find_library(SIMAVR_LIBRARY simavr)
  find_library(ELF_LIBRARY elf)
  if(SIMAVR_INCLUDE_DIR AND SIMAVR_LIBRARY AND ELF_LIBRARY)
    set(SIMC_HAVE_SIMAVR ON)
  elseif(SIMC_WITH_SIMAVR STREQUAL "ON")
    message(FATAL_ERROR "simavr was requested but libsimavr-dev/libelf-dev were not found")
  endif()
endif()
message(STATUS "simavr backend: ${SIMC_HAVE_SIMAVR}")

# The ESP32 simulator is a separate program, built once by "make esp32".
set(SIMC_QEMU_ESP32_DIR "${PROJECT_SOURCE_DIR}/build-esp32/dist" CACHE PATH "Where make esp32 leaves the ESP32 simulator")

# --- Modules --------------------------------------------------------------
add_subdirectory(src/core)
add_subdirectory(src/mcu)
add_subdirectory(src/displays)
add_subdirectory(src/sim-analog)
add_subdirectory(src/sim-digital)
add_subdirectory(src/instruments)
add_subdirectory(src/library)
add_subdirectory(src/modelgen)
add_subdirectory(src/importer)
if(SIMC_BUILD_UI)
  add_subdirectory(src/ui)
endif()

if(SIMC_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

install(DIRECTORY data/biblioteca-basica
        DESTINATION ${CMAKE_INSTALL_DATADIR}/${SIMC_APP_ID})
install(DIRECTORY ${SIMC_QEMU_ESP32_DIR}/ DESTINATION lib/${SIMC_APP_ID}/qemu-esp32
        USE_SOURCE_PERMISSIONS OPTIONAL)
if(EXISTS ${SIMC_QEMU_ESP32_DIR}/rom)
  install(FILES tools/esp32-rom/LEIA-ME.txt tools/esp32-rom/LICENSE-Apache-2.0.txt
          DESTINATION lib/${SIMC_APP_ID}/qemu-esp32/rom)
endif()
# Ajuda → Manual opens the one in the language of the interface.
install(FILES docs/manual/PiscaLab-manual-pt.pdf docs/manual/PiscaLab-manual-en.pdf docs/manual/PiscaLab-manual-zh-TW.pdf
        DESTINATION ${CMAKE_INSTALL_DATADIR}/${SIMC_APP_ID}/manual)
install(FILES LICENSE THIRD_PARTY.md README.md
        DESTINATION ${CMAKE_INSTALL_DOCDIR})
