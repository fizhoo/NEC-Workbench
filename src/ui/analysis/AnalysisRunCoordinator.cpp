#include "ui/analysis/AnalysisRunCoordinator.h"

#include "analysis/GainDirection.h"
#include "analysis/OptimizationBaseline.h"
#include "analysis/SolverInput.h"
#include "nec/NecParser.h"
#include "nec/NecSetupConverter.h"
#include "ui/BottomPanel.h"
#include "ui/DisplayFormat.h"
#include "ui/WorkbenchStatusBar.h"
#include "ui/analysis/AnalysisReadiness.h"
#include "ui/analysis/AverageGainArchive.h"
#include "ui/analysis/AverageGainResultsView.h"
#include "ui/bottom/RawOutputView.h"
#include "ui/bottom/RunHistoryView.h"
#include "ui/bottom/RunLogView.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <QTimer>

#include <cmath>
#include <utility>

namespace necwb::ui {
AnalysisRunCoordinator::AnalysisRunCoordinator(AnalysisRunStore& store, BottomPanel& panel,
    WorkbenchStatusBar& statusBar, QObject* parent)
    : QObject(parent), store_(store), panel_(panel), statusBar_(statusBar),
      solverRun_(new SolverRun(this))
{
    connect(solverRun_, &SolverRun::started, this, [this] {
        activityPhase_ = tr("Solving");
        updateActivity();
        setStatus(tr("Running"));
        appendOutput(tr("Solver started.\n"));
    });
    connect(solverRun_, &SolverRun::outputReady, this,
        [this](const QByteArray& output) { appendOutput(QString::fromLocal8Bit(output)); });
    connect(solverRun_, &SolverRun::finished, this,
        [this](const SolverRunResult& run) { finish(run); });
}

void AnalysisRunCoordinator::setEngineSource(std::function<RunEngine()> source)
{
    engineSource_ = std::move(source);
}

void AnalysisRunCoordinator::setReferenceImpedanceSource(std::function<double()> source)
{
    referenceImpedance_ = std::move(source);
}

auto AnalysisRunCoordinator::startAnalysis(
    const RunDeck& deck, const analysis::FrequencyPlan& patternPlan) -> bool
{
    const auto generatedSetup = nec::NecSetupConverter{}.convert(
        nec::NecParser{}.parse(deck.generatedDeck));
    const auto note = patternPlanNote(deck.generatedDeck, generatedSetup, patternPlan);
    const auto started = start(deck, {.purpose = Purpose::Analysis,
        .runType = QStringLiteral("analysis"), .summary = note, .activity = tr("NEC analysis"),
        .solverInput = analysis::prepareSolverInput(deck.generatedDeck, generatedSetup, patternPlan),
        .expectation = {.need = analysis::SolveNeed::UsableResults}});
    if (!note.isEmpty()) statusBar_.showMessage(note, 8000);
    return started;
}

auto AnalysisRunCoordinator::startQuickSweep(const RunDeck& deck,
    const model::FrequencyDefinition& sweep, bool includeRadiation) -> bool
{
    return start(deck, {.purpose = Purpose::Analysis, .runType = QStringLiteral("quick-sweep"),
        .summary = tr("%1–%2 MHz · %3 points · %4")
                       .arg(formatDecimal(sweep.startMHz), formatDecimal(model::frequencyEndMHz(sweep)))
                       .arg(sweep.count)
                       .arg(includeRadiation ? tr("with RP") : tr("impedance/current")),
        .activity = tr("Quick frequency sweep"),
        .solverInput = analysis::prepareFrequencySweepInput(
            deck.generatedDeck, sweep, includeRadiation),
        .expectation = {.need = analysis::SolveNeed::UsableResults}});
}

auto AnalysisRunCoordinator::startAverageGainTest(const RunDeck& deck, double frequencyMHz,
    analysis::AverageGainEnvironment environment) -> bool
{
    if (isRunning()) return false;
    averageGainFrequencyMHz_ = frequencyMHz;
    averageGainEnvironment_ = environment;
    // The record's summary is written when the result arrives; the AGT's lossless deck gets
    // no model fingerprint, so no optimization study ever takes it as a baseline.
    return start(deck, {.purpose = Purpose::AverageGainTest,
        .runType = QStringLiteral("average-gain-test"), .activity = tr("Average Gain Test"),
        .solverInput = analysis::prepareAverageGainTestInput(
            deck.generatedDeck, frequencyMHz, environment),
        .expectation = {.need = analysis::SolveNeed::AverageGain, .environment = environment}});
}

auto AnalysisRunCoordinator::startBaseline(const RunDeck& deck,
    const analysis::FrequencyPlan& frequencyPlan,
    const analysis::OptimizationObjectiveSpec& objective) -> bool
{
    return start(deck, {.purpose = Purpose::OptimizationBaseline,
        .runType = QStringLiteral("optimization-baseline"),
        .summary = tr("Optimization baseline · %1 frequencies")
                       .arg(analysis::frequencyPlanPoints(frequencyPlan).size()),
        .activity = tr("Running optimization baseline"),
        .solverInput = analysis::prepareOptimizationInput(
            deck.generatedDeck, frequencyPlan, objective),
        .expectation = {.need = analysis::SolveNeed::FeedpointsOrRadiation},
        // A baseline is judged against the study's reference, which may differ from the model's.
        .referenceImpedanceOhms = objective.referenceImpedance});
}

auto AnalysisRunCoordinator::startPeakSearch(
    const RunDeck& deck, double frequencyMHz, bool aboveGroundOnly) -> bool
{
    return start(deck, {.purpose = Purpose::OptimizationPeakSearch,
        .runType = QStringLiteral("optimization-peak-search"),
        .summary = tr("Sampled peak (5° grid) at %1 MHz").arg(formatDecimal(frequencyMHz)),
        .activity = tr("Finding sampled peak"),
        .solverInput = analysis::prepareMaximumGainSearchInput(
            deck.generatedDeck, frequencyMHz, aboveGroundOnly),
        .expectation = {.need = analysis::SolveNeed::RadiationPeak, .frequencyMHz = frequencyMHz}});
}

auto AnalysisRunCoordinator::start(const RunDeck& deck, Run run) -> bool
{
    if (isRunning()) return false;
    const auto engine = engineSource_ ? engineSource_() : RunEngine{};
    const auto failureTitle = run.purpose == Purpose::AverageGainTest
        ? tr("AGT Failed") : tr("Run Failed");
    auto record = store_.create(engine.backendId, deck.sourceFile.isEmpty()
            ? QStringLiteral("Untitled model.nec") : deck.sourceFile,
        run.runType, {}, engine.executablePath);
    record.summary = run.summary;
    if (run.purpose != Purpose::AverageGainTest) {
        record.modelFingerprint = QString::fromStdString(
            analysis::optimizationModelFingerprint(run.solverInput));
    }
    store_.save(record);
    // A run that never starts leaves no folder, so the Runs tab shows no "Starting" row.
    const auto discard = [this, &record, &failureTitle](const QString& message) {
        store_.remove(record.directory);
        emit preparationFailed(failureTitle, message);
        return false;
    };
    if (!QFileInfo::exists(record.directory))
        return discard(tr("Could not create the solver run folder."));

    const auto archived = run.purpose != Purpose::AverageGainTest
        || writeAverageGainArchive(record.directory, averageGainFrequencyMHz_,
            averageGainEnvironment_);
    const auto prepared = archived
        ? solverRun_->prepare({record.directory, engine.backendId, engine.executablePath,
              engine.timeoutSeconds, run.solverInput, deck.authoredSource, run.expectation})
        : SolverRunPrepared{SolverRunPreparation::FileError, {}, {}};
    if (!prepared.ready()) {
        return discard(prepared.status == SolverRunPreparation::FileError
                ? tr("Could not write the solver input.") : prepared.detail);
    }

    engine_ = engine;
    record_ = std::move(record);
    run_ = std::move(run);
    deckIdentity_ = analysis::solverDeckIdentity(deck.generatedDeck);
    runDirectory_ = record_->directory;
    outputPath_ = QDir(runDirectory_).filePath(QStringLiteral("model.out"));
    startSolver(prepared.command);
    return true;
}

void AnalysisRunCoordinator::startSolver(const analysis::SolverCommand& command)
{
    panel_.runs()->addActiveRun(*record_);
    refreshLatestRun();
    panel_.rawOutput()->clear();
    const auto program = QString::fromStdString(command.executable);
    QStringList arguments;
    for (const auto& argument : command.arguments) {
        arguments.append(QString::fromStdString(argument));
    }
    auto commandText = tr("%1 %2").arg(program, arguments.join(QLatin1Char(' ')));
    auto standardInputDescription = QString{};
    if (!command.standardInput.empty()) {
        const auto names = QString::fromStdString(command.standardInput)
                               .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        standardInputDescription = names.size() >= 2
            ? tr("\nStandard input: %1 → %2").arg(names[0], names[1])
            : tr("\nStandard input supplied");
        commandText += standardInputDescription;
    }
    const auto context = runContext(*record_);
    panel_.runLog()->beginRun(context, commandText, runDirectory_);
    panel_.openForRun();
    appendOutput(tr("Engine: %1\n%2\nRun folder: %3\nCommand: %4 %5\n\n")
        .arg(engine_.description, context, runDirectory_, program,
            arguments.join(QLatin1Char(' '))) + standardInputDescription + QStringLiteral("\n"));

    activityName_ = run_.activity;
    activityPhase_ = tr("Starting solver");
    elapsed_.start();
    updateActivity();
    if (activityTimer_ == nullptr) {
        activityTimer_ = new QTimer(this);
        activityTimer_->setInterval(250);
        connect(activityTimer_, &QTimer::timeout, this, [this] { updateActivity(); });
    }
    activityTimer_->start();
    if (run_.purpose == Purpose::AverageGainTest)
        emit averageGainStarted(averageGainFrequencyMHz_, averageGainEnvironment_, context);
    statusBar_.showMessage(tr("Running %1…").arg(run_.activity));
    solverRun_->start();
    emit runningChanged();
}

auto AnalysisRunCoordinator::isRunning() const noexcept -> bool
{
    return solverRun_->isRunning();
}

void AnalysisRunCoordinator::cancel()
{
    if (!isRunning()) return;
    activityPhase_ = tr("Canceling");
    panel_.runLog()->setStopEnabled(false);
    updateActivity();
    appendOutput(tr("\nCancellation requested; stopping solver.\n"));
    solverRun_->cancel();
}

void AnalysisRunCoordinator::cancelAndWait()
{
    solverRun_->cancelAndWait();
}

auto AnalysisRunCoordinator::activeRunDirectory() const -> QString
{
    return isRunning() ? runDirectory_ : QString{};
}

auto AnalysisRunCoordinator::runFolder() const -> QString
{
    return runDirectory_.isEmpty() ? latestStoredRunDirectory_ : runDirectory_;
}

void AnalysisRunCoordinator::refreshLatestRun()
{
    const auto recentRuns = store_.loadRecent(100);
    latestStoredRunDirectory_ = recentRuns.empty() ? QString{} : recentRuns.front().directory;
}

void AnalysisRunCoordinator::setRunNote(const QString& id, const QString& note)
{
    if (record_ && record_->id == id) record_->userNote = note;
}

void AnalysisRunCoordinator::finish(const SolverRunResult& run)
{
    const auto& process = run.process;
    const auto processSucceeded = process.status == SolverProcessStatus::Succeeded;
    if (process.status == SolverProcessStatus::FailedToStart)
        appendOutput(tr("\nFailed to start solver: %1\n").arg(process.detail));
    else if (process.status == SolverProcessStatus::TimedOut)
        appendOutput(tr("\nRun exceeded the %1-second timeout; solver stopped.\n")
            .arg(engine_.timeoutSeconds));
    activityPhase_ = processSucceeded ? tr("Parsing results") : tr("Finishing run");
    updateActivity();

    // What the run needed from the report: results, a baseline, a sampled peak or an AGT value.
    const auto completed = run.met();
    const auto averageGain = run_.purpose == Purpose::AverageGainTest;
    analysis::AnalysisResult result;
    if (processSucceeded && run.outputRead) {
        panel_.rawOutput()->setText(QString::fromLocal8Bit(run.output));
        result = run.outcome.result;
        result.referenceImpedanceOhms = run_.referenceImpedanceOhms.value_or(
            referenceImpedance_ ? referenceImpedance_() : 50.0);
        if (averageGain) {
            finishAverageGain(result, run.output.size(), run.outcome.averageGainIntegrated);
        } else if (record_) {
            setRunResultMetadata(*record_, result, run.output.size());
            panel_.runs()->updateRun(*record_);
        }
        if (run_.purpose == Purpose::OptimizationPeakSearch) {
            if (const auto& peak = run.outcome.peak; completed && peak) {
                record_->summary = tr("Sampled peak %1 · %2 MHz")
                    .arg(fromCore(analysis::formatGain({.gainDb = peak->metrics.peakGainDb,
                        .thetaDegrees = peak->metrics.peakThetaDegrees,
                        .phiDegrees = peak->metrics.peakPhiDegrees,
                        .component = analysis::RadiationComponent::Total,
                        .frequencyMHz = peak->frequencyMHz,
                        .sampleStep = std::nullopt}).text))
                    .arg(formatDecimal(peak->frequencyMHz));
                store_.save(*record_);
            } else {
                appendOutput(tr(
                    "\nThe sampled-peak search produced no usable multi-angle radiation pattern.\n"));
            }
        }
    } else if (processSucceeded && averageGain) {
        const auto message = tr("The solver did not produce a readable model.out file.");
        emit averageGainFailed(message, message, runContext(*record_));
    } else if (record_) {
        if (averageGain) {
            const auto message = process.detail.isEmpty()
                ? tr("The solver did not complete the Average Gain Test.") : process.detail;
            emit averageGainFailed(message, message, runContext(*record_));
        }
        record_->outputBytes = run.outputBytes;
        panel_.runs()->updateRun(*record_);
        panel_.rawOutput()->setText(tr(
            "This run did not complete successfully. Its partial solver output was not loaded "
            "or parsed, preventing large canceled runs from blocking the interface.\n\n"
            "Run folder: %1").arg(runDirectory_));
    }

    const auto status = statusText(run);
    if (record_) record_->durationSeconds = process.durationSeconds;
    setStatus(status);
    if (record_) emit runFinished({run_.purpose, completed, status, *record_, result, deckIdentity_});
    appendOutput(tr("\n\nRun status: %1\nElapsed: %2 seconds\n")
        .arg(status).arg(formatDecimal(process.durationSeconds)));
    statusBar_.showMessage(tr("%1 %2. Artifacts: %3")
        .arg(activityName(), status.toLower(), runDirectory_), 10000);
    completeActivity(status);
    panel_.finishRun(completed);
    if (!completed && process.status != SolverProcessStatus::Canceled)
        panel_.showTab(BottomPanel::Tab::RunLog);
    emit runningChanged();
    refreshLatestRun();
}

void AnalysisRunCoordinator::finishAverageGain(
    const analysis::AnalysisResult& result, qint64 outputBytes, bool integrated)
{
    if (integrated) {
        appendOutput(tr("\nThe solver did not report an AGT summary; NEC Workbench integrated "
                        "the requested radiation grid.\n"));
    }
    const auto context = runContext(*record_);
    record_->outputBytes = outputBytes;
    record_->frequencyCount = 1;
    if (!result.averagePowerGain) {
        emit averageGainFailed(tr("The solver output contains no AVERAGE POWER GAIN value."),
            tr("No average power gain was reported."), context);
        panel_.runs()->updateRun(*record_);
        return;
    }
    const auto perfectGround
        = averageGainEnvironment_ == analysis::AverageGainEnvironment::PerfectGround;
    const auto assessment = analysis::assessAverageGain(
        *result.averagePowerGain, perfectGround ? 2.0 : 1.0);
    record_->summary = tr("AGT %1 · %2")
        .arg(formatDecimal(assessment.normalizedGain))
        .arg(averageGainClassificationName(assessment.classification));
    emit averageGainCompleted(assessment, averageGainFrequencyMHz_, averageGainEnvironment_,
        result.averagingSolidAnglePi, context);
    if (!writeAverageGainArchive(runDirectory_, averageGainFrequencyMHz_,
            averageGainEnvironment_, assessment, result.averagingSolidAnglePi))
        appendOutput(tr("\nWarning: could not write agt.json to the run folder.\n"));
    const auto expectedSolidAngle = perfectGround ? 2.0 : 4.0;
    if (result.averagingSolidAnglePi
        && std::abs(*result.averagingSolidAnglePi - expectedSolidAngle) > 0.01) {
        appendOutput(tr("\nWarning: solver reported a %1π averaging solid angle; expected %2π.\n")
            .arg(formatDecimal(*result.averagingSolidAnglePi), formatDecimal(expectedSolidAngle)));
    }
    panel_.runs()->updateRun(*record_);
}

auto AnalysisRunCoordinator::statusText(const SolverRunResult& run) const -> QString
{
    const auto& process = run.process;
    const auto succeeded = process.status == SolverProcessStatus::Succeeded;
    if (process.status == SolverProcessStatus::TimedOut) return tr("Timed out");
    if (process.status == SolverProcessStatus::Canceled) return tr("Canceled");
    if (run.met()) return tr("Completed");
    if (succeeded) {
        switch (run_.purpose) {
        case Purpose::AverageGainTest:
            return tr("Failed (AGT result missing)");
        case Purpose::OptimizationPeakSearch:
            return tr("Failed (sampled peak missing)");
        case Purpose::OptimizationBaseline:
            return tr("Failed (baseline results missing)");
        case Purpose::Analysis:
            return tr("Failed (solver finished but produced no readable results)");
        }
    }
    if (process.status == SolverProcessStatus::FailedToStart) return tr("Failed to start");
    return tr("Failed (exit %1)").arg(process.exitCode);
}

auto AnalysisRunCoordinator::activityName() const -> QString
{
    switch (run_.purpose) {
    case Purpose::AverageGainTest:
        return tr("Average Gain Test");
    case Purpose::OptimizationPeakSearch:
        return tr("Sampled-peak search");
    case Purpose::OptimizationBaseline:
        return tr("Optimization baseline");
    case Purpose::Analysis:
        break;
    }
    return run_.runType == QStringLiteral("quick-sweep") ? tr("Quick sweep") : tr("Analysis");
}

void AnalysisRunCoordinator::appendOutput(const QString& text)
{
    if (text.isEmpty()) return;
    panel_.runLog()->append(text);
    if (!runDirectory_.isEmpty()) {
        QFile logFile(QDir(runDirectory_).filePath(QStringLiteral("run.log")));
        if (logFile.open(QIODevice::WriteOnly | QIODevice::Append)) logFile.write(text.toUtf8());
    }
}

void AnalysisRunCoordinator::updateActivity()
{
    auto detail = tr("%1 · %2 · %3 s")
        .arg(activityName_, activityPhase_)
        .arg(formatDecimal(elapsed_.isValid() ? elapsed_.elapsed() / 1000.0 : 0.0));
    const QFileInfo output(outputPath_);
    if (output.exists() && output.size() > 0)
        detail += tr(" · output %1").arg(formatByteSize(output.size()));
    panel_.runLog()->setActivity(detail);
    if (activityTimer_ != nullptr && activityTimer_->isActive())
        statusBar_.setRunning(elapsed_.elapsed() / 1000.0);
}

void AnalysisRunCoordinator::completeActivity(const QString& status)
{
    if (activityTimer_ != nullptr) activityTimer_->stop();
    activityPhase_ = status;
    panel_.runLog()->finishRun(status == tr("Completed"));
    updateActivity();
    statusBar_.setRunFinished(status, status == tr("Completed"),
        elapsed_.isValid() ? elapsed_.elapsed() / 1000.0 : 0.0);
}

void AnalysisRunCoordinator::setStatus(const QString& status)
{
    if (!record_) return;
    record_->status = status;
    store_.save(*record_);
    panel_.runs()->updateRun(*record_);
}

}
