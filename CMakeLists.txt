cmake_minimum_required(VERSION 3.21)

project(NecWorkbench VERSION 0.1.0 LANGUAGES CXX)

# Pre-release label shown to users (About box); leave empty for a final release.
set(NECWB_VERSION_LABEL "alpha.7")
if(NECWB_VERSION_LABEL)
    set(NECWB_DISPLAY_VERSION "${PROJECT_VERSION}-${NECWB_VERSION_LABEL}")
else()
    set(NECWB_DISPLAY_VERSION "${PROJECT_VERSION}")
endif()
set(NECWB_COPYRIGHT "Copyright © 2026 Adam Young. GPL-3.0-or-later.")
# For the packaging workflows: the package names and the release tag come from here.
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/necwb-version.txt" CONTENT "${NECWB_DISPLAY_VERSION}\n")

# Single-configuration builds without a type compile unoptimized, which makes the GUI
# noticeably slower; default to an optimized build that keeps debug symbols.
if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

option(NECWB_BUILD_GUI "Build the Qt desktop application" ON)
option(NECWB_BUILD_TESTS "Build automated tests" ON)
option(NECWB_WARNINGS_AS_ERRORS "Fail the build on missing-field-initializers warnings (GCC, Clang)" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(necwb_core
    src/analysis/AdaptiveSearch.cpp
    src/analysis/AdaptiveSearch.h
    src/analysis/AnalysisResult.cpp
    src/analysis/AverageGainTest.cpp
    src/analysis/DifferentialEvolutionSearch.cpp
    src/analysis/DifferentialEvolutionSearch.h
    src/analysis/FeedChain.cpp
    src/analysis/FeedChain.h
    src/analysis/FrequencyPlan.cpp
    src/analysis/FrequencyComparison.h
    src/analysis/GainDirection.cpp
    src/analysis/GainDirection.h
    src/analysis/HistoricalOverlayCompatibility.cpp
    src/analysis/HistoricalOverlayCompatibility.h
    src/analysis/MatchNetwork.cpp
    src/analysis/MatchNetwork.h
    src/analysis/NecOutputParser.cpp
    src/analysis/NelderMeadSearch.cpp
    src/analysis/NelderMeadSearch.h
    src/analysis/OptimizationBaseline.cpp
    src/analysis/OptimizationBaseline.h
    src/analysis/OptimizationObjective.cpp
    src/analysis/OptimizationPreset.cpp
    src/analysis/OptimizationPreset.h
    src/analysis/PatternRequests.cpp
    src/analysis/PatternRequests.h
    src/analysis/ReferenceRunSelection.cpp
    src/analysis/ReferenceRunSelection.h
    src/analysis/ResultSummary.cpp
    src/analysis/SegmentCurrentDisplay.cpp
    src/analysis/SegmentCurrentDisplay.h
    src/analysis/ResultSummary.h
    src/analysis/SegmentationConvergence.cpp
    src/analysis/FrequencyBands.cpp
    src/analysis/FrequencyBands.h
    src/analysis/SmithChart.cpp
    src/analysis/SmithChart.h
    src/analysis/SolveGroups.cpp
    src/analysis/SolveGroups.h
    src/analysis/SolveOutcome.cpp
    src/analysis/SolveOutcome.h
    src/analysis/Touchstone.cpp
    src/analysis/Touchstone.h
    src/analysis/TransmissionLine.cpp
    src/analysis/TransmissionLine.h
    src/analysis/TwoPort.cpp
    src/analysis/TwoPort.h
    src/analysis/SolverCommand.cpp
    src/analysis/SolverInput.cpp
    src/geometry/OrthographicProjection.cpp
    src/model/AntennaModel.cpp
    src/model/SurfacePatch.h
    src/model/SegmentPlacement.cpp
    src/model/WireGeometry.cpp
    src/model/AutoSegmentation.cpp
    src/model/LengthUnit.cpp
    src/model/ModelBounds.cpp
    src/model/ModelBounds.h
    src/model/FeedChain.cpp
    src/model/FeedChain.h
    src/model/FeedChainEdit.cpp
    src/model/FeedChainEdit.h
    src/model/ModelSetup.cpp
    src/model/ModelSummary.cpp
    src/model/ModelSummary.h
    src/model/SegmentSharing.cpp
    src/model/SegmentSharing.h
    src/model/WireGauge.cpp
    src/nec/FeedChainComment.cpp
    src/nec/FeedChainComment.h
    src/nec/NecDocument.cpp
    src/nec/NecCardCatalog.cpp
    src/nec/NecCardCatalog.h
    src/nec/NecCardFieldEditor.cpp
    src/nec/NecCardFieldEditor.h
    src/nec/DeckGeometryUnits.cpp
    src/nec/NecModelChecker.cpp
    src/nec/NecModelConverter.cpp
    src/nec/NecParser.cpp
    src/nec/ParseNumber.h
    src/nec/NecSetupConverter.cpp
    src/nec/NecSourceEditor.cpp
    src/nec/NecSourceEditor.h
    src/nec/NecSourceCache.cpp
    src/nec/NecSourceCache.h
    src/nec/NecSymbolEditor.cpp
    src/nec/NecSymbolResolver.cpp
    src/nec/SegmentationEdit.cpp
    src/nec/SourceChanges.cpp
    src/nec/SourcePositions.cpp
    src/nec/NecWriter.cpp
)

target_include_directories(necwb_core PUBLIC src)
target_compile_features(necwb_core PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(necwb_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(necwb_core PRIVATE -Wall -Wextra -Wpedantic)
    # Warning kinds that have slipped in before fail the build where CI asks for it.
    if(NECWB_WARNINGS_AS_ERRORS)
        target_compile_options(necwb_core PRIVATE -Werror=missing-field-initializers)
    endif()
endif()

if(NECWB_BUILD_GUI)
    # Svg: the toolbar and tree icons are SVG files, drawn by Qt SVG's icon engine; without it
    # they draw nothing and icon-only buttons vanish, so a build without it must fail.
    find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Svg)
    qt_standard_project_setup()

    qt_add_library(necwb_ui STATIC
        src/ui/MainWindow.cpp
        src/ui/MainWindow.h
        src/ui/BottomPanel.cpp
        src/ui/BottomPanel.h
        src/ui/CenterViewHeader.cpp
        src/ui/CenterViewHeader.h
        src/ui/PackageCheck.cpp
        src/ui/PackageCheck.h
        src/ui/SettingsCleanup.cpp
        src/ui/SettingsCleanup.h
        src/ui/ExampleLocator.cpp
        src/ui/ExampleLocator.h
        src/ui/SolverLocator.cpp
        src/ui/SolverLocator.h
        src/ui/SolverSettings.cpp
        src/ui/SolverSettings.h
        src/ui/WorkbenchLayout.cpp
        src/ui/WorkbenchLayout.h
        src/ui/WorkbenchStatusBar.cpp
        src/ui/WorkbenchStatusBar.h
        src/ui/WorkspaceDensity.cpp
        src/ui/WorkspaceDensity.h
        src/ui/WorkbenchToolBar.cpp
        src/ui/WorkbenchToolBar.h
        src/ui/modeltree/ModelColumn.cpp
        src/ui/modeltree/ModelColumn.h
        src/ui/modeltree/ModelTree.cpp
        src/ui/modeltree/ModelTree.h
        src/ui/modeltree/PropertiesPane.cpp
        src/ui/modeltree/PropertiesPane.h
        src/ui/modeltree/VariablesSection.cpp
        src/ui/modeltree/VariablesSection.h
        src/ui/results/KeyNumberStrip.cpp
        src/ui/results/KeyNumberStrip.h
        src/ui/results/LiveSolve.cpp
        src/ui/results/LiveSolve.h
        src/ui/results/ResultFullView.cpp
        src/ui/results/ResultFullView.h
        src/ui/results/ResultState.h
        src/ui/results/ResultThumbnail.cpp
        src/ui/results/ResultThumbnail.h
        src/ui/results/ResultsColumn.cpp
        src/ui/results/ResultsColumn.h
        src/ui/results/ResultsController.cpp
        src/ui/results/ResultsController.h
        src/ui/results/SolveSelector.cpp
        src/ui/results/SolveSelector.h
        src/ui/ElidedLabel.h
        src/ui/FlowLayout.cpp
        src/ui/FlowLayout.h
        src/ui/FrequencyStepping.cpp
        src/ui/WheelGuard.cpp
        src/ui/WheelGuard.h
        src/ui/FrequencyStepping.h
        src/ui/FileIo.h
        src/ui/ParameterFieldStyle.cpp
        src/ui/ParameterFieldStyle.h
        src/ui/bottom/ProblemsView.cpp
        src/ui/bottom/ProblemsView.h
        src/ui/bottom/RawOutputView.cpp
        src/ui/bottom/RawOutputView.h
        src/ui/bottom/RunHistoryView.cpp
        src/ui/bottom/RunHistoryView.h
        src/ui/bottom/RunLogView.cpp
        src/ui/bottom/RunLogView.h
        src/ui/analysis/AnalysisSetupEditor.cpp
        src/ui/analysis/AnalysisSetupEditor.h
        src/ui/analysis/AmateurBandDialog.cpp
        src/ui/analysis/AmateurBandDialog.h
        src/ui/analysis/AnalysisReadiness.cpp
        src/ui/analysis/AnalysisReadiness.h
        src/ui/analysis/AnalysisRequestEditor.cpp
        src/ui/analysis/AnalysisRequestEditor.h
        src/ui/analysis/AnalysisRunCoordinator.cpp
        src/ui/analysis/AnalysisRunCoordinator.h
        src/ui/analysis/AnalysisRunStore.cpp
        src/ui/analysis/AnalysisRunStore.h
        src/ui/analysis/AverageGainArchive.cpp
        src/ui/analysis/AverageGainArchive.h
        src/ui/analysis/AverageGainDialog.cpp
        src/ui/analysis/AverageGainDialog.h
        src/ui/analysis/AverageGainResultsView.cpp
        src/ui/analysis/AverageGainResultsView.h
        src/ui/analysis/ConvergenceWorkspace.cpp
        src/ui/analysis/ConvergenceWorkspace.h
        src/ui/analysis/HistoricalOverlayControl.cpp
        src/ui/analysis/HistoricalOverlayControl.h
        src/ui/analysis/ImpedanceResultsView.cpp
        src/ui/analysis/ImpedanceResultsView.h
        src/ui/analysis/QuickSweepDialog.cpp
        src/ui/analysis/QuickSweepDialog.h
        src/ui/analysis/ResultsSummaryView.cpp
        src/ui/analysis/ResultsSummaryView.h
        src/ui/analysis/ResultReferenceController.cpp
        src/ui/analysis/ResultReferenceController.h
        src/ui/analysis/ResultData.cpp
        src/ui/analysis/ResultData.h
        src/ui/analysis/MeasuredData.cpp
        src/ui/analysis/MeasuredData.h
        src/ui/analysis/MeasuredMenu.cpp
        src/ui/analysis/MeasuredMenu.h
        src/ui/analysis/RunReviewWindow.cpp
        src/ui/analysis/RunReviewWindow.h
        src/ui/analysis/SolverProcessRunner.cpp
        src/ui/analysis/SolverProcessRunner.h
        src/ui/analysis/SolverRun.cpp
        src/ui/analysis/SolverRun.h
        src/ui/analysis/SmithChartWidget.cpp
        src/ui/analysis/SmithChartWidget.h
        src/ui/analysis/FeedPartStyle.cpp
        src/ui/analysis/FeedPartStyle.h
        src/ui/analysis/NetworkStrip.cpp
        src/ui/analysis/NetworkStrip.h
        src/ui/analysis/ChainEdit.h
        src/ui/analysis/SmithChartView.cpp
        src/ui/analysis/SmithChartView.h
        src/ui/analysis/SweepPlotsView.cpp
        src/ui/analysis/SweepPlotsView.h
        src/ui/analysis/CurrentAntennaView.cpp
        src/ui/analysis/CurrentAntennaView.h
        src/ui/analysis/FieldResultsViews.cpp
        src/ui/analysis/FieldResultsViews.h
        src/ui/analysis/RadiationSurfaceMesh.cpp
        src/ui/analysis/RadiationSurfaceMesh.h
        src/ui/cards/CardFields.cpp
        src/ui/cards/CardTables.cpp
        src/ui/cards/CardTables.h
        src/ui/cards/CardFields.h
        src/ui/cards/CompactNumberDelegate.cpp
        src/ui/cards/CompactNumberDelegate.h
        src/ui/cards/SymbolCells.cpp
        src/ui/cards/VariableMenu.cpp
        src/ui/cards/SymbolCells.h
        src/ui/cards/VariableMenu.h
        src/ui/cards/WireCardEditor.cpp
        src/ui/cards/WireCardEditor.h
        src/ui/cards/StructuredCardEditor.cpp
        src/ui/cards/StructuredCardEditor.h
        src/ui/cards/RowHeightCap.cpp
        src/ui/cards/RowHeightCap.h
        src/ui/cards/SymbolPrompt.cpp
        src/ui/cards/SymbolPrompt.h
        src/ui/editor/NecEditor.cpp
        src/ui/editor/NecEditor.h
        src/ui/editor/NecHighlighter.cpp
        src/ui/editor/NecHighlighter.h
        src/ui/editor/SourceHistory.cpp
        src/ui/editor/SourceHistory.h
        src/ui/geometry/GeometryView.cpp
        src/ui/geometry/GeometryView.h
        src/ui/geometry/LabelPlacer.h
        src/ui/geometry/GeometryInteractionView.cpp
        src/ui/geometry/GeometryInteractionView.h
        src/ui/ColorScale.cpp
        src/ui/ColorScale.h
        src/ui/geometry/GeometryWorkspace.cpp
        src/ui/geometry/GeometryWorkspace.h
        src/ui/geometry/GeometryPlanes.cpp
        src/ui/geometry/InfoLine.cpp
        src/ui/geometry/GeometryPlanes.h
        src/ui/geometry/GeometryPreview.cpp
        src/ui/geometry/GeometryPreview.h
        src/ui/geometry/GeometrySettings.h
        src/ui/geometry/EngineeringSpinBox.cpp
        src/ui/geometry/EngineeringSpinBox.h
        src/ui/geometry/AutoSegmentationDialog.cpp
        src/ui/geometry/AutoSegmentationDialog.h
        src/ui/geometry/Geometry3DView.cpp
        src/ui/geometry/Geometry3DView.h
        src/ui/geometry/GeometrySettingsDialog.cpp
        src/ui/geometry/GeometrySettingsDialog.h
        src/ui/optimization/OptimizationWorkspace.cpp
        src/ui/optimization/OptimizationWorkspace.h
        src/ui/optimization/OptimizationWorkspaceCandidates.cpp
        src/ui/optimization/OptimizationWorkspaceFrequencies.cpp
        src/ui/optimization/OptimizationWorkspaceLayout.cpp
        src/ui/optimization/OptimizationWorkspaceObjective.cpp
        src/ui/optimization/OptimizationWorkspaceSession.cpp
        src/ui/optimization/OptimizationWorkspaceSupport.cpp
        src/ui/optimization/OptimizationWorkspaceSupport.h
        src/ui/optimization/OptimizationComparePanel.cpp
        src/ui/optimization/OptimizationComparePanel.h
        src/ui/optimization/OptimizerWindow.cpp
        src/ui/optimization/OptimizerWindow.h
        src/ui/optimization/CandidateEvaluator.cpp
        src/ui/optimization/CandidateEvaluator.h
        src/ui/optimization/DirectionStrategyDialog.cpp
        src/ui/optimization/DirectionStrategyDialog.h
        src/ui/model/ParameterEditor.cpp
        src/ui/model/ParameterEditor.h
        src/ui/start/RecentModels.cpp
        src/ui/start/RecentModels.h
        src/ui/start/ExampleModels.cpp
        src/ui/start/ExampleModels.h
        src/ui/start/StartPanel.cpp
        src/ui/start/StartPanel.h
        src/ui/setup/FeedChainEditor.cpp
        src/ui/setup/FeedChainEditor.h
        src/ui/setup/MatchNetworkEditor.cpp
        src/ui/setup/MatchNetworkEditor.h
        src/ui/setup/SetupEditor.cpp
        src/ui/setup/SetupEditor.h
    )
    qt_add_resources(necwb_ui necwb_icons
        PREFIX "/icons"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons"
        FILES
            resources/icons/analysis.svg
            resources/icons/check.svg
            resources/icons/fit.svg
            resources/icons/frequency-sweep.svg
            resources/icons/geometry.svg
            resources/icons/ground.svg
            resources/icons/help.svg
            resources/icons/loads.svg
            resources/icons/nec-deck.svg
            resources/icons/networks.svg
            resources/icons/new.svg
            resources/icons/open.svg
            resources/icons/optimize.svg
            resources/icons/quick-sweep.svg
            resources/icons/redo.svg
            resources/icons/requests.svg
            resources/icons/run.svg
            resources/icons/save.svg
            resources/icons/settings.svg
            resources/icons/sources.svg
            resources/icons/stop.svg
            resources/icons/structured-cards.svg
            resources/icons/transmission-lines.svg
            resources/icons/undo.svg
            resources/icons/revert.svg
            resources/icons/validate.svg
            resources/icons/variables.svg
    )
    target_link_libraries(necwb_ui PUBLIC necwb_core Qt6::Widgets Qt6::Svg)
    target_compile_definitions(necwb_ui PUBLIC NECWB_DISPLAY_VERSION="${NECWB_DISPLAY_VERSION}")
    if(MSVC)
        target_compile_options(necwb_ui PRIVATE /W4 /permissive-)
    else()
        target_compile_options(necwb_ui PRIVATE -Wall -Wextra -Wpedantic)
        if(NECWB_WARNINGS_AS_ERRORS)
            target_compile_options(necwb_ui PRIVATE -Werror=missing-field-initializers)
        endif()
    endif()

    qt_add_executable(nec-workbench src/app/main.cpp)
    target_link_libraries(nec-workbench PRIVATE necwb_ui)
    if(WIN32)
        set_target_properties(nec-workbench PROPERTIES WIN32_EXECUTABLE TRUE)
        # Product name, version, description and copyright in the executable's properties.
        if(NECWB_VERSION_LABEL)
            set(NECWB_RC_FILEFLAGS "VS_FF_PRERELEASE")
        else()
            set(NECWB_RC_FILEFLAGS "0")
        endif()
        configure_file(packaging/nec-workbench.rc.in nec-workbench.rc @ONLY)
        target_sources(nec-workbench PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/nec-workbench.rc")
    endif()

    install(TARGETS nec-workbench
        BUNDLE DESTINATION .
        RUNTIME DESTINATION bin
    )
    install(FILES LICENSE
        DESTINATION share/licenses/nec-workbench
    )
    # The examples in the repository, named so that a local file in examples/ never ships.
    install(FILES
        "examples/20m-dipole-with-feedline.nec"
        "examples/20m-loaded-mobile-whip.nec"
        "examples/20m-moxon-rectangle.nec"
        "examples/20m-whip-with-l-network.nec"
        "examples/2m-3-element-yagi.nec"
        "examples/40m-inverted-v.nec"
        "examples/40m-phased-vertical-array.nec"
        "examples/40m-symbolic-dipole.nec"
        "examples/40m-vertical-elevated-radials.nec"
        "examples/80-40m-trap-dipole.nec"
        "examples/80-6 ocfd.nec"
        "examples/80-6 ocfd fence sloper.nec"
        "examples/80-6 ocfd measured.s1p"
        "examples/dipole.nec"
        "examples/geometry-gm-array.nec"
        "examples/geometry-gr-array.nec"
        "examples/geometry-gx-symmetry.nec"
        DESTINATION share/nec-workbench/examples
    )
    # The user guide and the two pages it links to, named so the private notes in docs/ never
    # ship (ExampleLocator.h, shippedDocuments).
    install(FILES
        "docs/user-guide.md"
        "docs/nec-card-support.md"
        "docs/nec-validation-reference.md"
        DESTINATION share/nec-workbench/doc
    )

    if(UNIX AND NOT APPLE)
        install(FILES packaging/nec-workbench.desktop
            DESTINATION share/applications
        )
        install(FILES packaging/nec-workbench.svg
            DESTINATION share/icons/hicolor/scalable/apps
        )
    endif()
endif()

if(NECWB_BUILD_TESTS)
    enable_testing()
    add_executable(necwb_core_tests tests/CoreTests.cpp)
    target_link_libraries(necwb_core_tests PRIVATE necwb_core)
    # Reads the shipped examples (examples/40m-inverted-v.nec).
    target_compile_definitions(necwb_core_tests PRIVATE NECWB_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME necwb_core_tests COMMAND necwb_core_tests)

    add_executable(necwb_model_lint_tests tests/ModelLintTests.cpp)
    target_link_libraries(necwb_model_lint_tests PRIVATE necwb_core)
    add_test(NAME necwb_model_lint_tests COMMAND necwb_model_lint_tests)

    # Compares the bundled engines' results: each with another build of itself, and OpenNEC
    # with nec2c (packaging/engines, packaging/decks).
    add_executable(necwb_engine_check tests/EngineCheck.cpp)
    target_link_libraries(necwb_engine_check PRIVATE necwb_core)
    # The differences list excuses values that differ, never a missing or broken output.
    add_test(NAME necwb_engine_check_tests
        COMMAND ${CMAKE_COMMAND} -DCHECK=$<TARGET_FILE:necwb_engine_check>
            -DDATA=${CMAKE_CURRENT_SOURCE_DIR}/tests/data/engine-check
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/engine-check-tests
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/EngineCheckTests.cmake)

    if(NECWB_BUILD_GUI)
        find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
        # One executable, run one group at a time, each group its own test, so a failure in one
        # leaves the others running and names its area. The executable is also the stand-in
        # solver the tests point Workbench at.
        add_executable(necwb_plot_tests
            tests/PlotSmokeMain.cpp
            tests/PlotSmokeSupport.cpp
            tests/PlotSmokeStartup.cpp
            tests/PlotSmokeFiles.cpp
            tests/PlotSmokeGeometry.cpp
            tests/PlotSmokeEditing.cpp
            tests/PlotSmokeSetup.cpp
            tests/PlotSmokeResults.cpp
            tests/PlotSmokeFeed.cpp
            tests/PlotSmokeMeasured.cpp
            tests/PlotSmokeOptimization.cpp
            tests/PlotSmokeValidation.cpp
            tests/SolverResultChecks.cpp)
        target_link_libraries(necwb_plot_tests PRIVATE necwb_ui Qt6::Test)
        target_compile_definitions(necwb_plot_tests PRIVATE NECWB_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
        set(NECWB_PLOT_TEST_ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1")
        # Offscreen Qt on Windows looks for fonts beside Qt, which ships none.
        if(WIN32)
            file(TO_CMAKE_PATH "$ENV{WINDIR}/Fonts" NECWB_WINDOWS_FONTS)
            list(APPEND NECWB_PLOT_TEST_ENVIRONMENT "QT_QPA_FONTDIR=${NECWB_WINDOWS_FONTS}")
        endif()
        # The groups that necwb_plot_tests --list prints.
        foreach(group IN ITEMS startup files geometry editing setup results feed measured optimization validation)
            add_test(NAME necwb_plot_tests_${group} COMMAND necwb_plot_tests --group ${group})
            set_tests_properties(necwb_plot_tests_${group} PROPERTIES
                ENVIRONMENT "${NECWB_PLOT_TEST_ENVIRONMENT}")
        endforeach()

        add_executable(necwb_optimization_tests tests/OptimizationEvaluatorTests.cpp)
        target_link_libraries(necwb_optimization_tests PRIVATE necwb_ui)
        add_test(NAME necwb_optimization_tests COMMAND necwb_optimization_tests)
    endif()
endif()
