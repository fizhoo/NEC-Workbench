#pragma once

#include "analysis/AnalysisResult.h"
#include "analysis/OptimizationBaseline.h"

#include <optional>
#include <span>
#include <vector>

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

// Whether a historical overlay's feedpoint sample stands for one of the current run's: the
// same source (tag and segment) at the same frequency.
[[nodiscard]] auto sameFeedpointSample(const FeedpointResult& current,
    const FeedpointResult& reference) -> bool;
// The reference feedpoints a historical overlay shows over the current ones, in the
// reference's order. The overlay status, the sweep plots and the Smith chart all use it.
[[nodiscard]] auto matchingReferenceFeedpoints(std::span<const FeedpointResult> current,
    std::span<const FeedpointResult> reference) -> std::vector<FeedpointResult>;

[[nodiscard]] auto evaluateHistoricalOverlayCompatibility(
    const AnalysisResult& current, const AnalysisResult& historical)
    -> HistoricalOverlayCompatibility;

}
