# SPDX-License-Identifier: GPL-3.0-or-later
# ui: the Qt desktop application. Everything but main.cpp goes in a
# library so the editor can be tested without starting the app.
add_library(simc_ui STATIC
  MainWindow.cpp MainWindow.h
  WaveformView.cpp WaveformView.h
  LogicAnalyzerView.cpp LogicAnalyzerView.h
  DiagnosticText.cpp DiagnosticText.h
  AnalysisPanel.cpp AnalysisPanel.h
  UiText.cpp UiText.h
  EditorDocument.cpp EditorDocument.h
  BoardCurrents.cpp BoardCurrents.h
  BoardFile.cpp BoardFile.h
  BoardText.cpp BoardText.h
  BoardExport.cpp BoardExport.h
  FootprintDialog.cpp FootprintDialog.h
  FootprintView.cpp FootprintView.h
  FootprintPicker.cpp FootprintPicker.h
  FootprintGallery.cpp FootprintGallery.h
  SymbolEditor.cpp SymbolEditor.h
  OwnFootprints.cpp OwnFootprints.h
  BoardView.cpp BoardView.h
  OutlineCommands.cpp OutlineCommands.h
  MillDialog.cpp MillDialog.h
  MillView.cpp MillView.h
  BoardPage.cpp BoardPage.h
  Render3D.cpp Render3D.h
  Board3DWindow.cpp
  OrientationCube.cpp Board3DWindow.h
  SymbolPainter.cpp SymbolPainter.h
  SchematicView.cpp SchematicView.h
  CardFilesBox.cpp
  PropertiesPanel.cpp PropertiesPanel.h
  LibraryPanel.cpp LibraryPanel.h
  QuickParts.cpp QuickParts.h
  LibraryDialog.cpp LibraryDialog.h
  SchematicFile.cpp SchematicFile.h
  SchematicPrint.cpp SchematicPrint.h
  SheetDialog.cpp SheetDialog.h
  SheetPainter.cpp SheetPainter.h
  PageBar.cpp
  NotePainter.cpp NotePainter.h
  Examples.cpp Examples.h
  ExampleCatalog.cpp ExampleCatalog.h
  Brand.cpp Brand.h
  Theme.cpp Theme.h
  Language.cpp Language.h
  LibraryStrings.h
  ProgramWatch.cpp ProgramWatch.h
  Project.cpp Project.h
  ProjectCard.cpp ProjectCard.h
  StartPage.cpp StartPage.h
  NewProjectDialog.cpp NewProjectDialog.h
  BugReportDialog.cpp BugReportDialog.h
  UpdateCheck.cpp UpdateCheck.h
  MultimeterPanel.cpp MultimeterPanel.h
  ScopePanel.cpp ScopePanel.h
  SerialPanel.cpp SerialPanel.h
  LibraryPicker.cpp LibraryPicker.h
  Icons.cpp Icons.h
  ScreenFit.cpp ScreenFit.h
  ToolBox.cpp ToolBox.h
  WavePreview.cpp WavePreview.h
  FloatingBox.cpp FloatingBox.h
  Knob.cpp Knob.h
  CurveView.cpp CurveView.h
  SemiconductorEditor.cpp SemiconductorEditor.h
  GeneratorDialog.cpp GeneratorDialog.h
  ImportDialog.cpp ImportDialog.h
  PdfView.cpp PdfView.h
  DatasheetDialog.cpp DatasheetDialog.h
  ComponentCreator.cpp ComponentCreator.h)
add_library(simc::ui ALIAS simc_ui)
target_include_directories(simc_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(simc_ui PUBLIC simc::core simc::sim_analog_qt simc::sim_digital simc::instruments simc::library simc::modelgen simc::importer simc::pcb Qt6::Widgets
  PRIVATE Qt6::Network PkgConfig::POPPLER_QT6)
target_link_libraries(simc_ui PUBLIC simc::mcu)
# Translations, inside the executable (":/idiomas/piscalab_en.qm").
file(GLOB SIMC_TS_FILES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/data/idiomas/*.ts)
qt_add_lrelease(simc_ui TS_FILES ${SIMC_TS_FILES} QM_FILES_OUTPUT_VARIABLE SIMC_QM_FILES)
foreach(qm ${SIMC_QM_FILES})
  get_filename_component(qm_name ${qm} NAME)
  set_source_files_properties(${qm} PROPERTIES QT_RESOURCE_ALIAS ${qm_name})
endforeach()
qt_add_resources(simc_ui "idiomas" PREFIX "/idiomas" FILES ${SIMC_QM_FILES})
# Which commit was built (shown in Ajuda → Sobre), to tell builds apart.
execute_process(COMMAND git log -1 "--format=%h %cd" --date=format:%Y-%m-%d\ %H:%M
                WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
                OUTPUT_VARIABLE SIMC_BUILD_INFO OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT SIMC_BUILD_INFO)
  set(SIMC_BUILD_INFO "sem git")
endif()
target_compile_definitions(simc_ui PUBLIC
  SIMC_APP_ID="${SIMC_APP_ID}"
  SIMC_VERSION="${PROJECT_VERSION}"
  SIMC_BUILD_INFO="${SIMC_BUILD_INFO}")
set_source_files_properties(Language.cpp PROPERTIES COMPILE_DEFINITIONS "SIMC_MANUAL_DIR=\"${PROJECT_SOURCE_DIR}/docs/manual\"")
set_source_files_properties(Brand.cpp PROPERTIES COMPILE_DEFINITIONS "SIMC_REPOSITORY=\"${SIMC_REPOSITORY}\"")

add_executable(simcircuito main.cpp)
target_link_libraries(simcircuito PRIVATE simc::ui)
set_target_properties(simcircuito PROPERTIES OUTPUT_NAME ${SIMC_APP_ID})
install(TARGETS simcircuito RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# Small marks of the style sheet: arrows of the lists and the check mark.
set(SIMC_MARKS seta-baixo.png seta-cima.png marcado.png)
foreach(mark ${SIMC_MARKS})
  set_source_files_properties(${PROJECT_SOURCE_DIR}/data/interface/${mark} PROPERTIES QT_RESOURCE_ALIAS ${mark})
  list(APPEND SIMC_MARK_FILES ${PROJECT_SOURCE_DIR}/data/interface/${mark})
endforeach()
qt_add_resources(simc_ui "interface" PREFIX "/interface" FILES ${SIMC_MARK_FILES})
