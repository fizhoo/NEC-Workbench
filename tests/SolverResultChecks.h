#pragma once

#include <QString>

#include <optional>

class QApplication;

// When NECWB_FAKE_SOLVER_MODE asks for it, the test binary acting as the solver answers with
// "hold" (stays running until killed, after writing NECWB_FAKE_SOLVER_STARTED if set) or
// "empty" (exits 0 with a report holding none of the tables Workbench reads). Returns the exit
// code, or nothing for the ordinary answer.
[[nodiscard]] auto fakeSolverAnswer(const QString& outputPath) -> std::optional<int>;

// A live solve stopped by destroying its owner calls nothing back, and a solver that finishes
// without readable results is reported as such, Live and full run, keeping the shown results.
[[nodiscard]] auto checkLiveShutdownAndEmptyResults(QApplication& application) -> int;
