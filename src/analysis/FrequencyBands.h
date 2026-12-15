#pragma once

#include <span>
#include <string_view>
#include <vector>

namespace necwb::analysis {

// A closed frequency range; frequencies on its edges, to the solver's printed precision,
// are inside it.
struct FrequencySpan {
    double lowMHz{};
    double highMHz{};

    [[nodiscard]] auto contains(double frequencyMHz) const -> bool;
};

// An amateur band by its usual name ("20 m"), with its IARU Region 2 / US edges.
struct AmateurBand {
    std::string_view name;
    FrequencySpan range;
};

// 160 m to 2 m, low to high.
[[nodiscard]] auto amateurBands() -> std::span<const AmateurBand>;
// The bands that hold at least one of the frequencies, low to high.
[[nodiscard]] auto bandsWithPoints(std::span<const double> frequenciesMHz)
    -> std::vector<AmateurBand>;

}
