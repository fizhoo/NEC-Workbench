#pragma once

#include "analysis/AnalysisResult.h"
#include "analysis/OptimizationBaseline.h"

#include <optional>
#include <span>

namespace necwb::analysis {

enum class HistoricalOverlayStatus {
    Compatible,
    Partial,
    NoMatchingData
};

struct HistoricalOverlayCompatibility {
    HistoricalOverlayStatus impedance{HistoricalOverlayStatus::NoMatchingData};
    HistoricalOverlayStatus radiation{HistoricalOverlayStatus::NoMatchingData};
};

// The reference pattern a historical overlay shows for one of the current run's patterns: one
// at the same frequency over the same directions (sample count and direction fingerprint),
// the one with the same RP index when several are. Nothing when none is. The overlay status
// and the 2D and 3D pattern views all use it.
[[nodiscard]] auto matchingReferencePattern(const RadiationCoverage& current,
    std::span<const RadiationCoverage> reference) -> std::optional<int>;

[[nodiscard]] auto evaluateHistoricalOverlayCompatibility(
    const AnalysisResult& current, const AnalysisResult& historical)
    -> HistoricalOverlayCompatibility;

}
