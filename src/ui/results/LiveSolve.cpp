#include "ui/results/LiveSolve.h"

#include "analysis/SolverInput.h"
#include "ui/DisplayFormat.h"
#include "ui/analysis/AnalysisReadiness.h"
#include "ui/analysis/SolverRun.h"

#include <QSignalBlocker>
#include <QTemporaryDir>
#include <QTimer>

#include <cmath>
#include <optional>

namespace necwb::ui {
namespace {

constexpr auto SlowAfterMs = 2000;

}

struct LiveSolve::Job {
    QTemporaryDir directory;
    SolverRun* run{};
    double frequencyMHz{};
};

LiveSolve::LiveSolve(QObject* parent) : QObject(parent)
{
    slow_ = new QTimer(this);
    slow_->setInterval(500);
    connect(slow_, &QTimer::timeout, this, [this] {
        if (!job_ || elapsed_.elapsed() < SlowAfterMs || !status_) return;
        status_(tr("Live run at %1 MHz… %2 s").arg(formatDecimal(job_->frequencyMHz))
            .arg(static_cast<double>(elapsed_.elapsed()) / 1000.0, 0, 'f', 1));
    });
}

LiveSolve::~LiveSolve()
{
    shutdown();
}

void LiveSolve::start(const std::string& generatedDeck, double frequencyMHz, const Solver& solver)
{
    cancel();
    // Its one-frequency copy replaces the deck's FR/XQ cards, which some decks need in place.
    if (const auto problem = requestRewriteProblem(generatedDeck); !problem.isEmpty()) {
        if (status_) status_(tr("Live run skipped: %1.").arg(problem));
        return;
    }
    auto job = std::make_shared<Job>();
    job->frequencyMHz = frequencyMHz;
    if (!job->directory.isValid()) {
        if (status_) status_(tr("Live run skipped: no temporary folder"));
        return;
    }
    model::FrequencyDefinition point;
    point.startMHz = frequencyMHz;
    point.count = 1;
    job->run = new SolverRun(this);
    const auto prepared = job->run->prepare({job->directory.path(), solver.backendId,
        solver.executable, solver.timeoutSeconds,
        analysis::prepareFrequencySweepInput(generatedDeck, point, true), std::nullopt,
        {.need = analysis::SolveNeed::UsableResults}});
    if (!prepared.ready()) {
        job->run->deleteLater();
        if (status_) {
            status_(prepared.status == SolverRunPreparation::CommandError
                    ? tr("Live run skipped: %1").arg(prepared.detail)
                    : tr("Live run skipped: no temporary folder"));
        }
        return;
    }
    connect(job->run, &SolverRun::finished, this,
        [this, raw = job.get()](const SolverRunResult& result) { finish(*raw, result); });
    job_ = job;
    elapsed_.start();
    slow_->start();
    job->run->start();
}

void LiveSolve::cancel()
{
    slow_->stop();
    if (!job_) return;
    // The canceled solve finishes on its own; keep its folder until then.
    auto job = std::move(job_);
    disconnect(job->run, nullptr, this, nullptr);
    connect(job->run, &SolverRun::finished, this, [job]() mutable {
        job->run->deleteLater();
        job.reset();
    });
    job->run->cancel();
}

void LiveSolve::shutdown()
{
    finished_ = nullptr;
    status_ = nullptr;
    slow_->stop();
    // The latest solve and any canceled ones still finishing: each solver is stopped without
    // reporting, then disconnected, which lets its folder go.
    for (auto* run : findChildren<SolverRun*>(Qt::FindDirectChildrenOnly)) {
        {
            const QSignalBlocker quiet(run);
            run->cancelAndWait();
        }
        disconnect(run, nullptr, this, nullptr);
    }
    job_.reset();
}

auto LiveSolve::isRunning() const -> bool
{
    return job_ && job_->run->isRunning();
}

void LiveSolve::setFinishedCallback(
    std::function<void(const analysis::AnalysisResult&, double)> callback)
{
    finished_ = std::move(callback);
}

void LiveSolve::setStatusCallback(std::function<void(const QString&)> callback)
{
    status_ = std::move(callback);
}

void LiveSolve::finish(Job& job, const SolverRunResult& result)
{
    if (job_.get() != &job) return;
    slow_->stop();
    const auto keep = job_;
    job_.reset();
    job.run->deleteLater();
    lastSeconds_ = static_cast<double>(elapsed_.elapsed()) / 1000.0;
    if (result.process.status != SolverProcessStatus::Succeeded || !result.outputRead) {
        const auto& detail = result.process.detail;
        if (status_) status_(tr("Live run at %1 MHz failed%2").arg(formatDecimal(job.frequencyMHz),
            detail.isEmpty() ? QString{} : tr(": %1").arg(detail)));
        return;
    }
    if (!result.outcome.met()) {
        if (status_) status_(tr("Live run at %1 MHz: solver finished but produced no readable "
            "results").arg(formatDecimal(job.frequencyMHz)));
        return;
    }
    if (status_) status_(tr("Live: %1 MHz solved in %2 s").arg(formatDecimal(job.frequencyMHz))
        .arg(lastSeconds_, 0, 'f', 2));
    if (finished_) finished_(result.outcome.result, job.frequencyMHz);
}

auto LiveSolve::bandCentreMHz(const model::FrequencyDefinition& frequency) -> double
{
    const auto end = model::frequencyEndMHz(frequency);
    const auto middle = (frequency.startMHz + end) / 2.0;
    auto best = frequency.startMHz;
    for (auto index = 0; index < frequency.count; ++index) {
        const auto value = model::frequencyAtIndex(frequency, index);
        if (std::abs(value - middle) < std::abs(best - middle)) best = value;
    }
    return best;
}

}
