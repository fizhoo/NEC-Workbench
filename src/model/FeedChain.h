#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace necwb::model {

// The feed system between the antenna's feedpoint and the radio: one main line, and parts
// placed at either end of it or along it, kept in the deck as "CM NECWB feed" and "CM NECWB
// match" comment lines (nec/FeedChainComment) and worked out after the solve
// (analysis/FeedChain, analysis/MatchNetwork). docs/design/feed-chain-order.md has the design.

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

// Where a part sits: at the feedpoint end, before the main line; along the main line, at a
// distance from the antenna; or at the radio end, after the main line.
enum class MatchPlace { Feedpoint, Radio, Along };

enum class MatchKind {
    SeriesInductor,
    ShuntInductor,
    SeriesCapacitor,
    ShuntCapacitor,
    SeriesResistor,
    ShuntResistor,
    // An ideal transformer, its ratio antenna side : radio side as for a balun.
    Transformer,
    SeriesLine,
    // A line in shunt, open or shorted at its far end.
    OpenStub,
    ShortStub,
    // The balun or unun: an ideal transformer of ratio antenna side : radio side (4 for a 4:1
    // balun, which turns 200 Ω into 50 Ω) with a fixed loss as a matched pad on its radio
    // side. A chain has one at most.
    Balun
};

// A new id for a part, never used before in this run.
[[nodiscard]] auto newPartId() -> std::uint64_t;

// One part of the feed system: a matching part or the balun.
struct MatchElement {
    MatchKind kind{MatchKind::SeriesInductor};
    MatchPlace place{MatchPlace::Feedpoint};
    // Henries, farads or ohms, or the transformer's or balun's impedance ratio; unused for a
    // line or stub.
    double value{};
    // The unloaded Q of an inductor or capacitor, as a series loss resistance; nothing for an
    // ideal part.
    std::optional<double> q;
    // The line of a series line or stub. A custom one without a loss point is lossless.
    FeedLine line;
    // The balun's fixed loss.
    double lossDb{};
    // Along only: the distance from the antenna along the main line, written in feet or meters.
    // It is kept as asked whatever the line's length (see effectiveDistance).
    double distanceMeters{};
    bool distanceInFeet{};
    // Who this part is while the app runs, kept by copies and given to each new part; never
    // written to the deck and never compared, so it tells parts apart through edits without
    // making equal chains differ.
    std::uint64_t id{newPartId()};

    // The same part: everything but the id, and the distance only along the line.
    [[nodiscard]] auto operator==(const MatchElement& other) const -> bool;
};

[[nodiscard]] auto isLineElement(MatchKind kind) -> bool;
[[nodiscard]] auto isReactiveElement(MatchKind kind) -> bool;

struct FeedChain {
    // The main line from the antenna to the radio.
    std::optional<FeedLine> line;
    // The source it feeds, by tag and segment; nothing for the first one, the lowest tag and
    // segment among the run's feedpoints.
    std::optional<std::pair<int, int>> source;
    // Every part, the balun included, in the order the deck lists them. Their electrical order
    // is electricalOrder's: by place, then distance, list order breaking ties.
    std::vector<MatchElement> match;

    // The same network: the line, the source and the parts in electrical order, so parts
    // listed in another order but at other places compare equal; ids are not compared.
    [[nodiscard]] auto operator==(const FeedChain& other) const -> bool;
    [[nodiscard]] auto empty() const -> bool { return !line && match.empty(); }
};

// Feedpoint 0, along the line 1, radio 2: the order of places from the antenna.
[[nodiscard]] auto placeRank(MatchPlace place) -> int;
// The parts' indices from the antenna toward the radio: by place, along the line by the
// distance asked for, and in list order where those are equal.
[[nodiscard]] auto electricalOrder(const FeedChain& chain) -> std::vector<std::size_t>;
// The main line's length; 0 without one.
[[nodiscard]] auto lineLength(const FeedChain& chain) -> double;
// Where a part along the line is worked out: its distance, or the line's end when that is
// shorter (0 without a line).
[[nodiscard]] auto effectiveDistance(const FeedChain& chain, const MatchElement& element)
    -> double;
// The balun's index in match: the last one there, which is the one that counts.
[[nodiscard]] auto balunIndex(const FeedChain& chain) -> std::optional<std::size_t>;
// The balun that counts, or nothing.
[[nodiscard]] auto findBalun(FeedChain& chain) -> MatchElement*;
[[nodiscard]] auto findBalun(const FeedChain& chain) -> const MatchElement*;
// A balun of this ratio (antenna side : radio side), loss and place.
[[nodiscard]] auto makeBalun(double ratio, double lossDb = 0.0,
    MatchPlace place = MatchPlace::Feedpoint) -> MatchElement;

// A part placed along the line where it cannot be: past the line's end, or with no line (or
// one of length 0). It is worked out at the end, or at the feedpoint end, and its distance
// is kept. Also a part that cannot be worked out at all (partProblem).
struct PartWarning {
    std::size_t index{};
    std::string message;
};
// Lengths as each is written (the part's distance in its own unit, the line's in its own), or
// all in feet or all in meters, as a page showing one length unit asks.
[[nodiscard]] auto partWarnings(const FeedChain& chain, std::optional<bool> inFeet = std::nullopt)
    -> std::vector<PartWarning>;
// What makes a part unusable, as the deck may say it: a value, ratio or Q not above 0, a
// negative balun loss or line length, a custom line's Z0 not above 0 or VF outside (0, 1].
// Such a part is read, kept and listed, but cannot be worked out, so neither can the feed system
// (analysis::chainStepTwoPort refuses it); partWarnings names it. Nothing for a usable part.
[[nodiscard]] auto partProblem(const MatchElement& element) -> std::optional<std::string>;
// "Shunt C", "Balun": a part's kind as the warnings name it.
[[nodiscard]] auto partKindName(MatchKind kind) -> std::string_view;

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
