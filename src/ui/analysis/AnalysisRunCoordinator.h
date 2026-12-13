#pragma once

#include "analysis/AnalysisResult.h"
#include "analysis/AverageGainTest.h"
#include "analysis/FrequencyPlan.h"
#include "analysis/OptimizationObjective.h"
#include "model/ModelSetup.h"
#include "ui/analysis/AnalysisRunStore.h"
#include "ui/analysis/SolverRun.h"

#include <QElapsedTimer>
#include <QObject>
#include <QString>

#include <functional>
#include <optional>
#include <string>

class QTimer;

namespace necwb::ui {

class BottomPanel;
class WorkbenchStatusBar;

// The model a run solves: the authored source, archived beside the solver deck, and the deck
// with its symbols resolved, which each workflow rewrites into its own solver input.
struct RunDeck {
    // The model's file; empty for an untitled model.
    QString sourceFile;
    std::string authoredSource;
    std::string generatedDeck;
};

// The engine a run uses, as the solver settings choose it.
struct RunEngine {
    QString backendId;
    QString executablePath;
    // The engine line of the run log: solverDescription() of the located engine.
    QString description;
    int timeoutSeconds{120};
};

// Run, Quick Sweep, the Average Gain Test, the optimizer's baseline and its sampled-peak
// search: the solves that make one numbered run each. The coordinator prepares the run
// (record, folder, solver deck and command), runs it through SolverRun, keeps the run log,
// the Runs row, the raw output and the run's status, and reports what the run produced.
// MainWindow decides when a workflow may start and presents what it reports.
class AnalysisRunCoordinator final : public QObject {
    Q_OBJECT

public:
    enum class Purpose { Analysis, AverageGainTest, OptimizationPeakSearch, OptimizationBaseline };

    // What a finished run produced, reported once its status is saved.
    struct Finished {
        Purpose purpose{Purpose::Analysis};
        // The run produced what its purpose needs.
        bool completed{};
        QString status;
        AnalysisRunRecord record;
        analysis::AnalysisResult result;
        // solverDeckIdentity() of the deck when the run started.
        std::string deckIdentity;
    };

    AnalysisRunCoordinator(AnalysisRunStore& store, BottomPanel& panel,
        WorkbenchStatusBar& statusBar, QObject* parent = nullptr);

    // Asked as each run starts: the engine the solver settings choose now.
    void setEngineSource(std::function<RunEngine()> source);
    // The model's SWR reference when a run finishes; a baseline uses its study's instead.
    void setReferenceImpedanceSource(std::function<double()> source);

    // Each returns whether the run was prepared and its solver launched; a solver that fails
    // to launch still ends the run through runFinished. A preparation failure is reported
    // through preparationFailed and leaves no run behind.
    // Run: the deck's own requests, with patterns at the plan's frequencies where the deck
    // allows it; the status bar says when it does not.
    auto startAnalysis(const RunDeck& deck, const analysis::FrequencyPlan& patternPlan) -> bool;
    auto startQuickSweep(const RunDeck& deck, const model::FrequencyDefinition& sweep,
        bool includeRadiation) -> bool;
    auto startAverageGainTest(const RunDeck& deck, double frequencyMHz,
        analysis::AverageGainEnvironment environment) -> bool;
    auto startBaseline(const RunDeck& deck, const analysis::FrequencyPlan& frequencyPlan,
        const analysis::OptimizationObjectiveSpec& objective) -> bool;
    auto startPeakSearch(const RunDeck& deck, double frequencyMHz, bool aboveGroundOnly) -> bool;

    [[nodiscard]] auto isRunning() const noexcept -> bool;
    void cancel();
    void cancelAndWait();

    // The running run's folder; empty when nothing runs.
    [[nodiscard]] auto activeRunDirectory() const -> QString;
    // The run started in this session, otherwise the newest run in the history.
    [[nodiscard]] auto runFolder() const -> QString;
    void refreshLatestRun();
    // Keeps the current run's note when the Runs tab edits it, so the next save keeps it too.
    void setRunNote(const QString& id, const QString& note);

signals:
    void runningChanged();
    void preparationFailed(const QString& title, const QString& message);
    void averageGainStarted(double frequencyMHz, analysis::AverageGainEnvironment environment,
        const QString& context);
    void averageGainCompleted(const analysis::AverageGainAssessment& assessment,
        double frequencyMHz, analysis::AverageGainEnvironment environment,
        std::optional<double> solidAnglePi, const QString& context);
    // message for the test's view, note for the model tree.
    void averageGainFailed(const QString& message, const QString& note, const QString& context);
    void runFinished(const necwb::ui::AnalysisRunCoordinator::Finished& run);

private:
    struct Run {
        Purpose purpose{Purpose::Analysis};
        QString runType{};
        QString summary{};
        QString activity{};
        std::string solverInput{};
        analysis::SolveExpectation expectation{};
        // A baseline's SWR reference; others use the model's.
        std::optional<double> referenceImpedanceOhms{};
    };

    auto start(const RunDeck& deck, Run run) -> bool;
    void fail(const QString& title, const QString& message);
    void startSolver(const analysis::SolverCommand& command);
    void finish(const SolverRunResult& run);
    void finishAverageGain(const analysis::AnalysisResult& result, qint64 outputBytes,
        bool integrated);
    [[nodiscard]] auto statusText(const SolverRunResult& run) const -> QString;
    [[nodiscard]] auto activityName() const -> QString;
    void appendOutput(const QString& text);
    void updateActivity();
    void completeActivity(const QString& status);
    void setStatus(const QString& status);

    AnalysisRunStore& store_;
    BottomPanel& panel_;
    WorkbenchStatusBar& statusBar_;
    SolverRun* solverRun_{};
    QTimer* activityTimer_{};
    std::function<RunEngine()> engineSource_;
    std::function<double()> referenceImpedance_;
    // The engine of the current or last run.
    RunEngine engine_;

    std::optional<AnalysisRunRecord> record_;
    Run run_;
    std::string deckIdentity_;
    double averageGainFrequencyMHz_{};
    analysis::AverageGainEnvironment averageGainEnvironment_{
        analysis::AverageGainEnvironment::FreeSpace};
    QString runDirectory_;
    QString outputPath_;
    QString latestStoredRunDirectory_;
    QElapsedTimer elapsed_;
    QString activityName_;
    QString activityPhase_;
};

}
