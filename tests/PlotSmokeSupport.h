#pragma once

// Shared by the plot smoke test groups (necwb_plot_tests --group <name>): the includes the
// workflows use, the failure and step macros, small widget lookups and the sample result.

#include "SolverResultChecks.h"
#include "analysis/SolveGroups.h"
#include "analysis/AnalysisResult.h"
#include "analysis/FrequencyComparison.h"
#include "analysis/HistoricalOverlayCompatibility.h"
#include "ui/DisplayFormat.h"
#include "ui/FileIo.h"
#include "ui/MainWindow.h"
#include "ui/start/ExampleModels.h"
#include "ui/analysis/SmithChartView.h"
#include "ui/analysis/SweepPlotsView.h"
#include "ui/ExampleLocator.h"
#include "ui/WorkbenchLayout.h"
#include "ui/WorkbenchToolBar.h"
#include "ui/results/KeyNumberStrip.h"
#include "ui/results/ResultFullView.h"
#include "ui/results/ResultsColumn.h"
#include "ui/results/ResultsController.h"
#include "ui/results/SolveSelector.h"
#include "ui/WorkbenchStatusBar.h"
#include "ui/analysis/AnalysisSetupEditor.h"
#include "ui/analysis/AnalysisRunStore.h"
#include "ui/analysis/ResultsSummaryView.h"
#include "ui/analysis/RunReviewWindow.h"
#include "ui/bottom/RunHistoryView.h"
#include "ui/analysis/AverageGainArchive.h"
#include "ui/analysis/AverageGainResultsView.h"
#include "ui/analysis/AnalysisRequestEditor.h"
#include "ui/analysis/ConvergenceWorkspace.h"
#include "ui/analysis/FieldResultsViews.h"
#include "ui/analysis/HistoricalOverlayControl.h"
#include "ui/cards/StructuredCardEditor.h"
#include "ui/cards/CompactNumberDelegate.h"
#include "ui/cards/SymbolCells.h"
#include "ui/cards/WireCardEditor.h"
#include "ui/editor/NecEditor.h"
#include "ui/PendingEditIndicator.h"
#include "ui/modeltree/ModelColumn.h"
#include "ui/modeltree/ModelTree.h"
#include "ui/modeltree/PropertiesPane.h"
#include "ui/modeltree/VariablesSection.h"
#include "ui/analysis/RadiationSurfaceMesh.h"
#include "ui/FlowLayout.h"
#include "ui/geometry/AutoSegmentationDialog.h"
#include "ui/ColorScale.h"
#include "ui/geometry/GeometryPlanes.h"
#include "ui/geometry/GeometryWorkspace.h"
#include "model/WireGeometry.h"
#include "ui/geometry/GeometryView.h"
#include "ui/geometry/InfoLine.h"
#include "ui/geometry/Geometry3DView.h"
#include "ui/optimization/OptimizationWorkspace.h"
#include "ui/optimization/OptimizationComparePanel.h"
#include "ui/model/ParameterEditor.h"
#include "ui/setup/SetupEditor.h"
#include "ui/start/RecentModels.h"
#include "ui/start/StartPanel.h"
#include "ui/SettingsCleanup.h"
#include "ui/SolverLocator.h"
#include "ui/SolverSettings.h"
#include "nec/NecParser.h"
#include "model/WireGauge.h"

#include <QApplication>
#include <array>
#include <functional>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QCryptographicHash>
#include <QDebug>
#include <QDoubleSpinBox>
#include <QEventLoop>
#include <QDialog>
#include <QElapsedTimer>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFontMetrics>
#include <QImage>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QGroupBox>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QListView>
#include <QMenu>
#include <QAbstractItemDelegate>
#include <QMouseEvent>
#include <QSpinBox>
#include <QPainter>
#include <QPalette>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QTemporaryDir>
#include <QTimer>
#include <QTextCursor>
#include <QTextDocument>
#include <QTableWidget>
#include <QTabWidget>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QToolButton>
#include <QPushButton>
#include <QWheelEvent>
#include <QShortcut>
#include <QScrollArea>
#include <QScrollBar>
#include <QScreen>
#include <QScopeGuard>
#include <QSettings>
#include <QSlider>
#include <QTest>
#include <QThread>
#include <QSplitter>
#include <QStandardPaths>
#include <QMainWindow>
#include <QStatusBar>

#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <cstdio>
#include <memory>
#include <numbers>
#include <vector>

#ifdef Q_OS_UNIX
#include <unistd.h>
#endif
#ifdef Q_OS_LINUX
#include <csignal>
#include <sys/resource.h>
#endif

// A step of a group: a workflow that returns 0, or EXIT_FAILURE after reporting its first
// failed check.
struct SmokeStep {
    const char* name;
    int (*run)(QApplication& application);
};

// The groups, each in its own PlotSmoke<Group>.cpp.
auto startupSteps() -> std::vector<SmokeStep>;
auto filesSteps() -> std::vector<SmokeStep>;
auto geometrySteps() -> std::vector<SmokeStep>;
auto editingSteps() -> std::vector<SmokeStep>;
auto setupSteps() -> std::vector<SmokeStep>;
auto resultsSteps() -> std::vector<SmokeStep>;
auto feedSteps() -> std::vector<SmokeStep>;
auto measuredSteps() -> std::vector<SmokeStep>;
auto optimizationSteps() -> std::vector<SmokeStep>;
auto validationSteps() -> std::vector<SmokeStep>;

inline auto smokeFailure(const char* checkpoint, const char* file, int line) -> int
{
    const auto* name = file;
    for (const auto* c = file; *c != '\0'; ++c)
        if (*c == '/' || *c == '\\') name = c + 1;
    std::fprintf(stderr, "Plot smoke failure at %s:%d: %s\n", name, line, checkpoint);
    std::fflush(stderr);
    return EXIT_FAILURE;
}

// An executable's file name as the PATH and the bundled lookup find it.
#ifdef Q_OS_WIN
inline const auto ExecutableSuffix = QStringLiteral(".exe");
#else
inline const auto ExecutableSuffix = QString{};
#endif

inline auto topLevelDialog(const QString& objectName) -> QDialog*
{
    for (auto* widget : QApplication::topLevelWidgets()) {
        if (widget->objectName() == objectName) return qobject_cast<QDialog*>(widget);
    }
    return nullptr;
}

// The optimizer lives in its own top-level window, outside the main window's children.
template <typename T>
auto optimizerChild(const QString& objectName) -> T*
{
    for (auto* widget : QApplication::topLevelWidgets()) {
        if (widget->objectName() == QStringLiteral("optimizerWindow"))
            return widget->findChild<T*>(objectName);
    }
    return nullptr;
}

inline auto hasCompactMargins(const QWidget& widget, int maximum) -> bool
{
    const auto* layout = widget.layout();
    if (layout == nullptr) return false;
    const auto margins = layout->contentsMargins();
    return margins.left() <= maximum && margins.top() <= maximum
        && margins.right() <= maximum && margins.bottom() <= maximum;
}

// A three-frequency result with currents and a θ×φ radiation grid, two patterns at 14.2 MHz.
auto sampleResult() -> necwb::analysis::AnalysisResult;

#define NECWB_SMOKE_FAILURE(checkpoint) smokeFailure(checkpoint, __FILE__, __LINE__)

// With NECWB_SMOKE_TRACE set, each top-level block says when it starts, so a run that hangs
// shows where.
#define NECWB_SMOKE_STEP() \
    do { \
        if (qEnvironmentVariableIsSet("NECWB_SMOKE_TRACE")) { \
            std::fprintf(stderr, "step at %s:%d\n", __FILE__, __LINE__); \
            std::fflush(stderr); \
        } \
    } while (false)
