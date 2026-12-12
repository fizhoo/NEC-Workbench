#include "ui/analysis/AnalysisReadiness.h"

#include "analysis/SolveGroups.h"
#include "analysis/SolverCommand.h"

#include <QAction>
#include <QCoreApplication>
#include <QFileInfo>
#include <QVariant>

namespace necwb::ui {
namespace {

auto tr(const char* text) -> QString
{
    return QCoreApplication::translate("AnalysisReadiness", text);
}

auto problemText(const analysis::RequestRewriteCheck& check) -> QString
{
    switch (check.block) {
    case analysis::RequestRewriteBlock::None:
        return {};
    case analysis::RequestRewriteBlock::SeveralConfigurations:
        return tr("this deck changes the model after its first solve");
    case analysis::RequestRewriteBlock::JoinsCardGroup:
        return tr("this deck's FR card separates two %1 groups, and the solver uses only the "
                  "second").arg(QString::fromStdString(check.group));
    }
    return {};
}

}

auto analysisReadiness(const AnalysisReadinessInput& input) -> AnalysisReadiness
{
    AnalysisReadiness readiness;
    auto& run = readiness.run;
    if (!input.modelChecked) run.append(tr("Run Check Model after the latest source change."));
    if (input.model == nullptr || input.model->empty()) run.append(tr("No valid geometry."));
    if (input.modelErrorCount != 0) {
        run.append(tr("Model check reports %1 error(s).")
                .arg(static_cast<qulonglong>(input.modelErrorCount)));
    }
    if (input.setup == nullptr || input.setup->excitations.empty())
        run.append(tr("No supported EX voltage source."));
    readiness.quickSweep = run;
    if (input.setup == nullptr || !input.setup->frequency)
        run.append(tr("No supported FR frequency definition."));
    readiness.averageGain = run;
    if (input.setup == nullptr
        || (!input.setup->executionRequest && input.setup->radiationPatterns.empty()))
        run.append(tr("No XQ or RP result request."));

    QStringList solver;
    if (!analysis::isBackendRunnable(input.backendId.toStdString()))
        solver.append(tr("The selected backend does not have a process adapter yet."));
    const QFileInfo executable(input.executablePath);
    if (input.executablePath.isEmpty()) {
        solver.append(tr("No solver executable selected."));
    } else if (!executable.exists() || !executable.isFile() || !executable.isExecutable()) {
        solver.append(tr("Solver executable path is not runnable."));
    }
    run.append(solver);
    readiness.quickSweep.append(solver);

    QStringList busy;
    if (const auto capacity = analysis::solverSegmentCapacity(
            input.backendId.toStdString(), input.executablePath.toStdString())) {
        // Includes undrawn geometry such as flat spirals, which the solver still segments.
        const auto segments = input.model == nullptr
            ? 0 : model::referencedSegmentCount(*input.model, 0);
        if (segments > *capacity) {
            busy.append(tr(
                "The selected NEC2dXS executable supports %1 segments, but this model has %2.")
                    .arg(*capacity).arg(segments));
        }
    }
    if (input.optimizationRunning) busy.append(tr("An optimization sweep is running."));
    if (input.convergenceRunning) busy.append(tr("A segmentation convergence study is running."));
    run.append(busy);
    readiness.quickSweep.append(busy);
    readiness.averageGain.append(busy);
    readiness.averageGain.append(solver);

    if (const auto reason = requestRewriteReason(tr("Quick Sweep"), input.source);
        !reason.isEmpty())
        readiness.quickSweep.append(reason);
    if (const auto reason = requestRewriteReason(tr("The Average Gain Test"), input.source, true);
        !reason.isEmpty())
        readiness.averageGain.append(reason);
    return readiness;
}

auto requestRewriteProblem(std::string_view source, bool removesGround) -> QString
{
    return problemText(analysis::checkRequestRewrite(source, removesGround));
}

auto requestRewriteReason(const QString& workflow, std::string_view source, bool removesGround)
    -> QString
{
    const auto check = analysis::checkRequestRewrite(source, removesGround);
    if (check.block == analysis::RequestRewriteBlock::SeveralConfigurations)
        return tr("%1 needs a deck that solves one configuration; %2.")
            .arg(workflow, problemText(check));
    if (check.block == analysis::RequestRewriteBlock::JoinsCardGroup)
        return tr("%1 cannot replace the deck's FR card: %2.").arg(workflow, problemText(check));
    return {};
}

auto patternPlanNote(std::string_view source, const model::ModelSetup& setup,
    const analysis::FrequencyPlan& plan) -> QString
{
    if (setup.radiationPatterns.empty() || plan.mode == analysis::FrequencyPlanMode::ModelSweep)
        return {};
    const auto problem = requestRewriteProblem(source);
    if (problem.isEmpty()) return {};
    return tr("Pattern frequencies not applied: %1, so it ran as written.").arg(problem);
}

void applyReadiness(QAction& action, const QStringList& blockers, bool busy)
{
    static constexpr auto readyToolTip = "readyToolTip";
    static constexpr auto readyStatusTip = "readyStatusTip";
    if (!action.property(readyToolTip).isValid()) {
        action.setProperty(readyToolTip, action.toolTip());
        action.setProperty(readyStatusTip, action.statusTip());
    }
    action.setEnabled(blockers.empty() && !busy);
    if (blockers.empty()) {
        action.setToolTip(action.property(readyToolTip).toString());
        action.setStatusTip(action.property(readyStatusTip).toString());
    } else {
        action.setToolTip(blockers.join(QLatin1Char('\n')));
        action.setStatusTip(blockers.front());
    }
}

}
