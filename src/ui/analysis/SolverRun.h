#pragma once

#include "analysis/SolveOutcome.h"
#include "analysis/SolverCommand.h"
#include "ui/analysis/SolverProcessRunner.h"

#include <QByteArray>
#include <QObject>
#include <QString>

#include <optional>
#include <string>

namespace necwb::ui {

struct SolverRunRequest {
    // An existing folder; the deck, the report and the solver's own files go here.
    QString directory;
    QString backendId;
    QString executable;
    int timeoutSeconds{120};
    // The solver deck, written as model.nec after formatting it for the backend.
    std::string solverDeck;
    // When given, written as model.source.nec beside it.
    std::optional<std::string> authoredSource;
    analysis::SolveExpectation expectation;
};

enum class SolverRunPreparation { Ready, FileError, CommandError };

struct SolverRunPrepared {
    SolverRunPreparation status{SolverRunPreparation::Ready};
    // For CommandError, why the command could not be built.
    QString detail;
    analysis::SolverCommand command;

    [[nodiscard]] auto ready() const noexcept -> bool
    {
        return status == SolverRunPreparation::Ready;
    }
};

struct SolverRunResult {
    SolverProcessResult process;
    // model.out was read: only after a successful process.
    bool outputRead{};
    QByteArray output;
    // The size of model.out on disk, whatever the process did.
    qint64 outputBytes{};
    // The report checked against the request's expectation; meaningful when outputRead.
    analysis::SolveOutcome outcome;

    // The process succeeded and its report has what the workflow needs.
    [[nodiscard]] auto met() const noexcept -> bool
    {
        return process.status == SolverProcessStatus::Succeeded && outputRead && outcome.met();
    }
};

// One solve, shared by every workflow: writes the deck, runs the solver, reads model.out,
// parses it and checks it against what the workflow needs. Each workflow keeps its own
// scheduling, cancellation and presentation.
class SolverRun final : public QObject {
    Q_OBJECT

public:
    explicit SolverRun(QObject* parent = nullptr);

    // Writes the files and builds the command; nothing runs until start().
    auto prepare(SolverRunRequest request) -> SolverRunPrepared;
    // Runs what prepare() readied.
    void start();
    [[nodiscard]] auto isRunning() const noexcept -> bool;
    void cancel();
    void cancelAndWait();

signals:
    void started();
    void outputReady(QByteArray output);
    void finished(necwb::ui::SolverRunResult result);

private:
    void complete(SolverProcessResult process);

    SolverProcessRunner* runner_{};
    SolverRunRequest request_;
    analysis::SolverCommand command_;
    bool prepared_{};
};

}
