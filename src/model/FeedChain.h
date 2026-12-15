#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace necwb::model {

// The feed system between the antenna's feedpoint and the radio: an optional balun or unun
// and an optional line, kept in the deck as "CM NECWB feed" comment lines
// (nec/FeedChainComment) and worked out after the solve (analysis/FeedChain).

enum class BalunPlace {
    // Between the feedpoint and the line, the usual coax-fed balun.
    Feedpoint,
    // Between the line and the radio, as for ladder line into a balun at the tuner.
    Radio
};

struct FeedBalun {
    // Antenna side : radio side, as impedances: 4 for a 4:1 balun, which turns 200 Ω into 50 Ω.
    double ratio{1.0};
    // A fixed loss, applied as a matched pad on the balun's radio side.
    double lossDb{};
    BalunPlace place{BalunPlace::Feedpoint};

    auto operator==(const FeedBalun&) const -> bool = default;
};

// Matched loss at one frequency, per 100 ft as datasheets give it.
struct LineLossPoint {
    double frequencyMHz{10.0};
    double dbPer100Feet{};

    auto operator==(const LineLossPoint&) const -> bool = default;
};

inline constexpr auto CustomLineType = "custom";

struct FeedLine {
    // A preset's name (analysis::linePresets), or CustomLineType.
    std::string type{"RG-213"};
    double lengthMeters{};
    // Written and shown in feet rather than meters.
    bool lengthInFeet{};
    // Custom only.
    double characteristicImpedanceOhms{50.0};
    double velocityFactor{0.66};
    LineLossPoint loss;
    // A second point splits the loss between √f (conductor) and f (dielectric); without one the
    // loss is all √f.
    std::optional<LineLossPoint> secondLoss;

    auto operator==(const FeedLine&) const -> bool = default;
};

struct FeedChain {
    std::optional<FeedBalun> balun;
    std::optional<FeedLine> line;
    // The source it feeds, by tag and segment; nothing for the first one, the lowest tag and
    // segment among the run's feedpoints.
    std::optional<std::pair<int, int>> source;

    auto operator==(const FeedChain&) const -> bool = default;
    [[nodiscard]] auto empty() const -> bool { return !balun && !line; }
};

// A line type with its datasheet figures: nominal Z0 and velocity factor, and the matched loss
// at two frequencies, which set its √f and f loss terms.
struct FeedLinePreset {
    std::string_view name;
    std::string_view description;
    double characteristicImpedanceOhms{};
    double velocityFactor{};
    LineLossPoint loss;
    LineLossPoint secondLoss;
};

[[nodiscard]] auto feedLinePresets() -> std::span<const FeedLinePreset>;
// By name, without regard to case; nothing for custom or an unknown name.
[[nodiscard]] auto findFeedLinePreset(std::string_view name) -> const FeedLinePreset*;

}
