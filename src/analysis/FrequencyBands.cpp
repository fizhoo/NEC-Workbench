#include "analysis/FrequencyBands.h"

#include "analysis/FrequencyComparison.h"

#include <algorithm>
#include <array>

namespace necwb::analysis {

namespace {

// IARU Region 2 / US band edges. 60 m spans the US channels, 5330.5 to 5406.4 kHz.
constexpr std::array Bands{
    AmateurBand{"160 m", {1.8, 2.0}},
    AmateurBand{"80 m", {3.5, 4.0}},
    AmateurBand{"60 m", {5.3305, 5.4064}},
    AmateurBand{"40 m", {7.0, 7.3}},
    AmateurBand{"30 m", {10.1, 10.15}},
    AmateurBand{"20 m", {14.0, 14.35}},
    AmateurBand{"17 m", {18.068, 18.168}},
    AmateurBand{"15 m", {21.0, 21.45}},
    AmateurBand{"12 m", {24.89, 24.99}},
    AmateurBand{"10 m", {28.0, 29.7}},
    AmateurBand{"6 m", {50.0, 54.0}},
    AmateurBand{"2 m", {144.0, 148.0}},
};

}

auto FrequencySpan::contains(double frequencyMHz) const -> bool
{
    return (frequencyMHz >= lowMHz || nearlyEqual(frequencyMHz, lowMHz))
        && (frequencyMHz <= highMHz || nearlyEqual(frequencyMHz, highMHz));
}

auto amateurBands() -> std::span<const AmateurBand>
{
    return Bands;
}

auto bandsWithPoints(std::span<const double> frequenciesMHz) -> std::vector<AmateurBand>
{
    std::vector<AmateurBand> bands;
    for (const auto& band : Bands) {
        if (std::ranges::any_of(frequenciesMHz,
                [&band](double frequency) { return band.range.contains(frequency); }))
            bands.push_back(band);
    }
    return bands;
}

}
