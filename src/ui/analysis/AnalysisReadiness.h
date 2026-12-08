#pragma once

#include "analysis/FrequencyPlan.h"
#include "model/AntennaModel.h"
#include "model/ModelSetup.h"

#include <QString>
#include <QStringList>

#include <cstddef>
#include <string_view>

class QAction;

namespace necwb::ui {

// What decides whether Run, Quick Sweep and the Average Gain Test can start.
struct AnalysisReadinessInput {
    bool modelChecked{};
    std::size_t modelErrorCount{};
    const model::AntennaModel* model{};
    const model::ModelSetup* setup{};
    // The deck as the solver reads it (card order is all the checks need).
    std::string_view source;
    QString backendId;
    QString executablePath;
    bool optimizationRunning{};
    bool convergenceRunning{};
};

// Why each workflow cannot start; empty when it can.
struct AnalysisReadiness {
    QStringList run;
    QStringList quickSweep;
    QStringList averageGain;
};

[[nodiscard]] auto analysisReadiness(const AnalysisReadinessInput& input) -> AnalysisReadiness;

// "<workflow> needs a deck that solves one configuration; …": the reason a workflow that
// rewrites the deck's FR/XQ/RP cards gives for a deck that changes the model between solves.
[[nodiscard]] auto singleConfigurationReason(const QString& workflow) -> QString;

// The status line for a Run whose pattern-frequency plan was not applied because the deck
// solves more than one configuration and runs as written; empty otherwise.
[[nodiscard]] auto patternPlanNote(std::string_view source, const model::ModelSetup& setup,
    const analysis::FrequencyPlan& plan) -> QString;

// Enables the action when nothing blocks it and it is not busy. A blocked action's tooltip
// lists why, and its status tip gives the first reason; a ready one has its own tips back.
void applyReadiness(QAction& action, const QStringList& blockers, bool busy);

}
