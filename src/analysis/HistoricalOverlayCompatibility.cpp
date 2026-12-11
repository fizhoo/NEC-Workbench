#include "analysis/HistoricalOverlayCompatibility.h"

#include "analysis/FrequencyComparison.h"
#include "analysis/OptimizationBaseline.h"

#include <algorithm>

namespace necwb::analysis {
namespace {

auto impedanceCompatibility(const AnalysisResult& current,
    const AnalysisResult& historical) -> HistoricalOverlayStatus
{
    if (current.feedpoints.empty() || historical.feedpoints.empty())
        return HistoricalOverlayStatus::NoMatchingData;

    auto matched = std::size_t{};
    for (const auto& sample : current.feedpoints) {
        const auto found = std::ranges::any_of(historical.feedpoints,
            [&sample](const auto& candidate) {
                return candidate.wireTag == sample.wireTag
                    && candidate.segment == sample.segment
                    && nearlyEqual(candidate.frequencyMHz, sample.frequencyMHz);
            });
        if (found) ++matched;
    }
    if (matched == 0) return HistoricalOverlayStatus::NoMatchingData;
    // Z0 does not matter: the overlay's SWR is recomputed against the current reference.
    return matched == current.feedpoints.size()
        ? HistoricalOverlayStatus::Compatible : HistoricalOverlayStatus::Partial;
}

auto radiationCompatibility(const AnalysisResult& current,
    const AnalysisResult& historical) -> HistoricalOverlayStatus
{
    const auto currentCoverage = optimizationResultCoverage(current).radiation;
    const auto historicalCoverage = optimizationResultCoverage(historical).radiation;
    if (currentCoverage.empty() || historicalCoverage.empty())
        return HistoricalOverlayStatus::NoMatchingData;

    const auto matched = static_cast<std::size_t>(std::ranges::count_if(currentCoverage,
        [&historicalCoverage](const auto& required) {
            return matchingReferencePattern(required, historicalCoverage).has_value();
        }));
    if (matched == 0) return HistoricalOverlayStatus::NoMatchingData;
    return matched == currentCoverage.size()
        ? HistoricalOverlayStatus::Compatible : HistoricalOverlayStatus::Partial;
}

}

auto matchingReferencePattern(const RadiationCoverage& current,
    std::span<const RadiationCoverage> reference) -> std::optional<int>
{
    std::optional<int> match;
    for (const auto& available : reference) {
        if (!nearlyEqual(available.frequencyMHz, current.frequencyMHz)
            || available.sampleCount != current.sampleCount
            || available.directionFingerprint != current.directionFingerprint) continue;
        if (available.patternIndex == current.patternIndex) return available.patternIndex;
        if (!match) match = available.patternIndex;
    }
    return match;
}

auto evaluateHistoricalOverlayCompatibility(const AnalysisResult& current,
    const AnalysisResult& historical) -> HistoricalOverlayCompatibility
{
    return {
        impedanceCompatibility(current, historical),
        radiationCompatibility(current, historical),
    };
}

}
