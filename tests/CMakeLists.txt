# SPDX-License-Identifier: GPL-3.0-or-later
# Catch2 comes from the distribution (apt install catch2); the build never
# downloads anything.
find_package(Catch2 3 QUIET)
if(NOT Catch2_FOUND)
  message(FATAL_ERROR "Catch2 v3 not found. Install it with: sudo apt install catch2 "
                      "(or configure with -DSIMC_BUILD_TESTS=OFF)")
endif()
include(Catch)

# Core tests: no Qt, no ngspice.
add_executable(test_core test_units.cpp test_circuit.cpp test_netlist.cpp test_schematic.cpp)
target_link_libraries(test_core PRIVATE simc::core Catch2::Catch2WithMain)
set_target_properties(test_core PROPERTIES AUTOMOC OFF)
catch_discover_tests(test_core)

# Analog simulation through libngspice.
add_executable(test_sim_analog test_ngspice.cpp)
target_link_libraries(test_sim_analog PRIVATE simc::sim_analog Catch2::Catch2WithMain)
set_target_properties(test_sim_analog PROPERTIES AUTOMOC OFF)
catch_discover_tests(test_sim_analog)

# Phase 5: precision levels, variants, curves and datasheet limits.
add_executable(test_semiconductors test_semiconductors.cpp)
target_link_libraries(test_semiconductors PRIVATE simc::instruments simc::library Catch2::Catch2WithMain)
set_target_properties(test_semiconductors PROPERTIES AUTOMOC OFF)
catch_discover_tests(test_semiconductors)

# Phase 6: model from datasheet points and import of user model files.
add_executable(test_phase6 test_phase6.cpp)
target_link_libraries(test_phase6 PRIVATE simc::modelgen simc::importer simc::library Catch2::Catch2WithMain)
target_compile_definitions(test_phase6 PRIVATE SIMC_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
set_target_properties(test_phase6 PROPERTIES AUTOMOC OFF)
catch_discover_tests(test_phase6)

# Background runner: signals arrive on the Qt thread.
add_executable(test_runner test_runner.cpp)
target_link_libraries(test_runner PRIVATE simc::sim_analog_qt Catch2::Catch2)
catch_discover_tests(test_runner)

if(SIMC_HAVE_SIMAVR)
  add_executable(test_mcu test_mcu.cpp)
  target_link_libraries(test_mcu PRIVATE simc::mcu_simavr Catch2::Catch2WithMain)
  target_compile_definitions(test_mcu PRIVATE
    SIMC_EXAMPLES_DIR="${PROJECT_SOURCE_DIR}/examples")
  set_target_properties(test_mcu PROPERTIES AUTOMOC OFF)
  catch_discover_tests(test_mcu)

  # Phase 8: user parts (box symbol) and the microcontroller co-simulation.
  add_executable(test_phase8 test_phase8.cpp)
  target_link_libraries(test_phase8 PRIVATE simc::mcu_simavr simc::sim_analog Catch2::Catch2WithMain)
  target_compile_definitions(test_phase8 PRIVATE SIMC_EXAMPLES_DIR="${PROJECT_SOURCE_DIR}/examples"
    SIMC_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  set_target_properties(test_phase8 PROPERTIES AUTOMOC OFF)
  catch_discover_tests(test_phase8)

  # Displays driven by programs (the drawings are the examples of the app).
  add_executable(test_displays test_displays.cpp)
  target_link_libraries(test_displays PRIVATE simc::mcu_simavr simc::sim_analog simc::displays simc::ui Catch2::Catch2WithMain)
  target_compile_definitions(test_displays PRIVATE SIMC_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  set_target_properties(test_displays PROPERTIES AUTOMOC OFF)
  catch_discover_tests(test_displays PROPERTIES SKIP_RETURN_CODE 4)
endif()

# ESP32: program images, and the chip in QEMU (skipped until "make esp32").
add_executable(test_esp32 test_esp32.cpp)
target_link_libraries(test_esp32 PRIVATE simc::mcu simc::sim_analog Catch2::Catch2WithMain)
target_compile_definitions(test_esp32 PRIVATE SIMC_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
set_target_properties(test_esp32 PROPERTIES AUTOMOC OFF)
# Catch2 also returns the number of failed checks: with 4 of them a failure
# would look like a skipped test, so stop at the third.
catch_discover_tests(test_esp32 EXTRA_ARGS --abortx 3 PROPERTIES SKIP_RETURN_CODE 4)

# Schematic editor (Phase 2), driven with simulated mouse and keyboard.
if(SIMC_BUILD_UI)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  add_executable(test_editor test_editor.cpp)
  target_link_libraries(test_editor PRIVATE simc::ui Qt6::Test Qt6::Network Catch2::Catch2)
  target_compile_definitions(test_editor PRIVATE SIMC_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  # The ESP32 runs against the clock on the wall there: alone, or the other
  # tests slow it down.
  catch_discover_tests(test_editor TEST_SPEC "~[esp32]" EXTRA_ARGS --abortx 3
    PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" SKIP_RETURN_CODE 4)
  catch_discover_tests(test_editor TEST_SPEC "[esp32]" TEST_LIST editor_esp32_tests EXTRA_ARGS --abortx 3
    PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" SKIP_RETURN_CODE 4 RUN_SERIAL TRUE)
endif()

# Open circuits in tabs, copy and paste between them.
if(SIMC_BUILD_UI)
  add_executable(test_tabs test_tabs.cpp)
  target_link_libraries(test_tabs PRIVATE simc::ui Qt6::Test Catch2::Catch2)
  catch_discover_tests(test_tabs PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# Themes and languages of the interface.
if(SIMC_BUILD_UI)
  add_executable(test_language test_language.cpp)
  target_link_libraries(test_language PRIVATE simc::ui Qt6::Test Catch2::Catch2)
  target_compile_definitions(test_language PRIVATE SIMC_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  catch_discover_tests(test_language PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# Datasheet in PDF: tables, graph calibration and the screen. The PDFs are
# drawn by the test itself, in the layouts manufacturers use.
if(SIMC_BUILD_UI)
  add_executable(test_datasheet test_datasheet.cpp)
  target_link_libraries(test_datasheet PRIVATE simc::ui Qt6::Test Catch2::Catch2)
  catch_discover_tests(test_datasheet PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# Digital circuits, fast and accurate modes (Phase 7).
add_executable(test_digital test_digital.cpp)
target_link_libraries(test_digital PRIVATE simc::sim_digital Catch2::Catch2WithMain)
set_target_properties(test_digital PROPERTIES AUTOMOC OFF)
catch_discover_tests(test_digital)

# Digital blocks: decoders, adders, registers, counters...
add_executable(test_blocks test_blocks.cpp)
target_link_libraries(test_blocks PRIVATE simc::sim_digital Catch2::Catch2WithMain)
set_target_properties(test_blocks PROPERTIES AUTOMOC OFF)
catch_discover_tests(test_blocks)

# Digital circuits running live (interactive mode)
add_executable(test_live test_live.cpp)
target_link_libraries(test_live PRIVATE simc::sim_digital Catch2::Catch2WithMain)
set_target_properties(test_live PROPERTIES AUTOMOC OFF)
catch_discover_tests(test_live PROPERTIES RUN_SERIAL TRUE)

# Instruments in the circuit and their wiring rules (Phase 3, telas/Imagem 2).
add_executable(test_instruments test_instruments.cpp)
target_link_libraries(test_instruments PRIVATE simc::instruments Catch2::Catch2WithMain)
set_target_properties(test_instruments PROPERTIES AUTOMOC OFF)
catch_discover_tests(test_instruments)

# Component libraries in layers, on-disk format and .zip (Phase 4, telas/Imagem 7).
pkg_check_modules(TEST_LIBZIP REQUIRED IMPORTED_TARGET libzip)
add_executable(test_library test_library.cpp)
target_link_libraries(test_library PRIVATE simc::library PkgConfig::TEST_LIBZIP Catch2::Catch2WithMain)
target_compile_definitions(test_library PRIVATE SIMC_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
set_target_properties(test_library PROPERTIES AUTOMOC OFF)
catch_discover_tests(test_library)
