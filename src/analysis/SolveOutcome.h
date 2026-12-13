#pragma once

#include "analysis/AnalysisResult.h"
#include "analysis/AverageGainTest.h"

#include <optional>
#include <string_view>

namespace necwb::analysis {

// What a workflow needs from a solver report before the solve counts as done.
enum class SolveNeed {
    // Any parsed report; the workflow judges the result itself (optimizer candidates).
    Report,
    // Feedpoints, currents or radiation (hasUsableResults): Run, Quick Sweep, Live.
    UsableResults,
    // Feedpoints or radiation; currents alone do not count (optimizer baseline).
    FeedpointsOrRadiation,
    // A total-gain pattern with more than one sample, nearest frequencyMHz (Find Sampled Peak).
    RadiationPeak,
    // An average power gain, as reported or integrated from the pattern for the environment
    // (Average Gain Test).
    AverageGain,
    // A feedpoint; the one nearest frequencyMHz is the answer (convergence).
    Feedpoint,
};

struct SolveExpectation {
    SolveNeed need{SolveNeed::UsableResults};
    // Keep only the deck's last solve, for decks run with their own FR/XQ order.
    bool lastSolveOnly{};
    // For RadiationPeak and Feedpoint.
    double frequencyMHz{};
    // For AverageGain.
    AverageGainEnvironment environment{AverageGainEnvironment::FreeSpace};
};

enum class SolveOutcomeStatus {
    Met,
    // The report is empty.
    EmptyReport,
    // The report lacks what the workflow needs.
    Missing,
};

struct SolveOutcome {
    SolveOutcomeStatus status{SolveOutcomeStatus::Missing};
    // The parsed report (its last solve with lastSolveOnly). For AverageGain, an integrated
    // value is filled in when the solver reported none.
    AnalysisResult result;
    // RadiationPeak: the peak found, when it has more than one sample.
    std::optional<RadiationPeak> peak;
    // Feedpoint: the feedpoint nearest the frequency.
    std::optional<FeedpointResult> feedpoint;
    // AverageGain: the value was integrated from the pattern, not reported.
    bool averageGainIntegrated{};

    [[nodiscard]] auto met() const noexcept -> bool { return status == SolveOutcomeStatus::Met; }
};

// Parses a solver report and checks it against what the workflow needs.
[[nodiscard]] auto evaluateSolveOutput(std::string_view report,
    const SolveExpectation& expectation) -> SolveOutcome;

}
