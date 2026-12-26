#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

class QAbstractItemModel;
class QApplication;

// Processes events until done() holds or the time runs out; returns done().
auto waitFor(QApplication& application, int milliseconds, const std::function<bool()>& done)
    -> bool;
// Sets the fake solver's mode for the processes started from here on; empty for the ordinary
// answer.
void setFakeSolverMode(const QByteArray& mode, const QString& startedPath = {});
// The text of each cell in a row.
[[nodiscard]] auto rowText(const QAbstractItemModel& model, int row) -> QStringList;

// When NECWB_FAKE_SOLVER_MODE asks for it, the test binary acting as the solver answers with
// "hold" (stays running until killed, after writing NECWB_FAKE_SOLVER_STARTED if set), "empty"
// (exits 0 with a report holding none of the tables Workbench reads), "agt" (exits 0 with a
// feedpoint and an average power gain) or "fail" (prints a line and exits 3). Returns the exit
// code, or nothing for the ordinary answer.
[[nodiscard]] auto fakeSolverAnswer(const QString& outputPath) -> std::optional<int>;

// A live solve stopped by destroying its owner calls nothing back, and a solver that finishes
// without readable results is reported as such, Live and full run, keeping the shown results.
[[nodiscard]] auto checkLiveShutdownAndEmptyResults(QApplication& application) -> int;

// The feed chain in the main window: the Smith and SWR views fit 1360x900 with a chain and a
// measured file; adding and removing the first feed line keeps the run current and the deck as
// it was; a match part dragged on the Smith chart is written when the drag ends, the chart
// staying in the center; a length saved at once is written.
[[nodiscard]] auto feedChainInMainWindow(QApplication& application) -> int;
// The network strip keeps its chips through runs, a Feed page edit, Undo, Redo and a frequency
// change (#44 left it blank after a second run).
[[nodiscard]] auto stripAfterRuns(QApplication& application) -> int;

// Run and the AGT: a run that cannot be prepared leaves nothing behind; through the main
// window, the record, its files, the Runs row and the status for a completed, failed,
// canceled and incomplete solve.
[[nodiscard]] auto runLifecycle(QApplication& application) -> int;
