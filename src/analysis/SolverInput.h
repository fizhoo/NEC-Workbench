#pragma once

#include "analysis/AnalysisResult.h"
#include "analysis/FrequencyPlan.h"
#include "analysis/OptimizationObjective.h"
#include "model/ModelSetup.h"

#include <span>
#include <string>
#include <string_view>

namespace necwb::analysis {

enum class RadiationSweepMode {
    CenterFrequencyOnly,
    RepresentativeFrequencies,
    EveryFrequency
};

[[nodiscard]] auto normalizeSolverDeck(std::string_view source) -> std::string;

// What the solver sees, for deciding whether results still apply. Unlike
// normalizeSolverDeck, stripped Z0 lines leave no blank line, so adding or
// removing a Z0 card does not change it.
[[nodiscard]] auto solverDeckIdentity(std::string_view source) -> std::string;

[[nodiscard]] auto formatSolverInputForBackend(std::string_view source,
    std::string_view backendId) -> std::string;

[[nodiscard]] auto prepareSolverInput(std::string_view source,
    const model::ModelSetup& setup,
    RadiationSweepMode mode = RadiationSweepMode::CenterFrequencyOnly) -> std::string;

// A deck whose requests cannot be replaced (checkRequestRewrite: it solves more than one
// configuration, or its FR separates two groups of LD, EX or NT/TL cards) is run as written:
// its own FR, XQ and RP cards keep the model it solves.
[[nodiscard]] auto prepareSolverInput(std::string_view source,
    const model::ModelSetup& setup,
    const FrequencyPlan& radiationFrequencies) -> std::string;

[[nodiscard]] auto prepareImpedanceInput(std::string_view source) -> std::string;

[[nodiscard]] auto prepareExplicitFrequencyInput(std::string_view source,
    std::span<const double> frequenciesMHz) -> std::string;

[[nodiscard]] auto prepareOptimizationInput(std::string_view source,
    const FrequencyPlan& frequencyPlan,
    const OptimizationObjectiveSpec& objective) -> std::string;

[[nodiscard]] auto prepareDirectionalOptimizationInput(std::string_view source,
    double frequencyMHz, double thetaDegrees, double phiDegrees,
    bool includeOppositeDirection, bool includeRearRegion = false) -> std::string;
// `includeRearHemisphere` adds a 5-degree grid so F/R (3D rear hemisphere) can see
// samples outside the forward cut.
[[nodiscard]] auto prepareDirectionalOptimizationInput(std::string_view source,
    std::span<const double> frequenciesMHz, double thetaDegrees, double phiDegrees,
    bool includeOppositeDirection, bool includeRearRegion = false,
    bool includeRearHemisphere = false) -> std::string;
[[nodiscard]] auto prepareDirectionalCutOptimizationInput(std::string_view source,
    std::span<const double> frequenciesMHz, DirectionalEvaluationMode mode,
    double cutAngleDegrees, bool includeRearHemisphere = false) -> std::string;

[[nodiscard]] auto prepareMaximumGainSearchInput(std::string_view source,
    double frequencyMHz, bool aboveGroundOnly) -> std::string;

[[nodiscard]] auto prepareFrequencySweepInput(std::string_view source,
    const model::FrequencyDefinition& sweep, bool includeRadiationPatterns) -> std::string;

}
