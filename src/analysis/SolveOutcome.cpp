#include "analysis/SolveOutcome.h"

#include "analysis/NecOutputParser.h"
#include "analysis/SolveGroups.h"

#include <algorithm>
#include <cmath>

namespace necwb::analysis {

auto evaluateSolveOutput(std::string_view report, const SolveExpectation& expectation)
    -> SolveOutcome
{
    SolveOutcome outcome;
    outcome.result = NecOutputParser{}.parse(report);
    if (expectation.lastSolveOnly) outcome.result = lastSolve(std::move(outcome.result));
    auto& result = outcome.result;

    auto met = false;
    switch (expectation.need) {
    case SolveNeed::Report:
        met = true;
        break;
    case SolveNeed::UsableResults:
        met = hasUsableResults(result);
        break;
    case SolveNeed::FeedpointsOrRadiation:
        met = !result.feedpoints.empty() || !result.radiation.empty();
        break;
    case SolveNeed::RadiationPeak:
        if (const auto peak = radiationPeakAtNearestFrequency(
                result.radiation, RadiationComponent::Total, expectation.frequencyMHz);
            peak && peak->sampleCount > 1) {
            outcome.peak = peak;
            met = true;
        }
        break;
    case SolveNeed::AverageGain:
        if (!result.averagePowerGain) {
            if (const auto integrated = integrateAverageGain(
                    result.radiation, expectation.environment)) {
                result.averagePowerGain = integrated->averagePowerGain;
                result.averagingSolidAnglePi = integrated->solidAnglePi;
                outcome.averageGainIntegrated = true;
            }
        }
        met = result.averagePowerGain.has_value();
        break;
    case SolveNeed::Feedpoint:
        if (!result.feedpoints.empty()) {
            outcome.feedpoint = *std::ranges::min_element(result.feedpoints, {},
                [frequency = expectation.frequencyMHz](const FeedpointResult& value) {
                    return std::abs(value.frequencyMHz - frequency);
                });
            met = true;
        }
        break;
    }
    outcome.status = report.empty() ? SolveOutcomeStatus::EmptyReport
        : met                       ? SolveOutcomeStatus::Met
                                    : SolveOutcomeStatus::Missing;
    return outcome;
}

}
