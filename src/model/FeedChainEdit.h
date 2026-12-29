#pragma once

#include "model/FeedChain.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace necwb::model {

// Edits of the feed system's physical list, as the Feed page makes them. Each names its part by
// id, never by row or number, so it stays the same part through any edit before it
// (docs/design/feed-chain-order.md §8).

// What the Feed page and the Smith chart have selected: a part, by id, or the main line (all
// its slices).
struct FeedSelection {
    enum class Kind { None, Part, MainLine };
    Kind kind{Kind::None};
    std::uint64_t id{};

    auto operator==(const FeedSelection&) const -> bool = default;
    [[nodiscard]] static auto part(std::uint64_t id) -> FeedSelection { return {Kind::Part, id}; }
    [[nodiscard]] static auto mainLine() -> FeedSelection { return {Kind::MainLine, 0}; }
};

// The part with this id: its index in match.
[[nodiscard]] auto partIndex(const FeedChain& chain, std::uint64_t id) -> std::optional<std::size_t>;
// At the same place: the same end, or the same distance along the line.
[[nodiscard]] auto samePlace(const MatchElement& first, const MatchElement& second) -> bool;
// The part next to this one toward the antenna (step -1) or the radio (+1) in electrical order,
// when it is at the same place: the only part it can swap with.
[[nodiscard]] auto moveNeighbour(const FeedChain& chain, std::uint64_t id, int step)
    -> std::optional<std::size_t>;
// Swaps the part with that neighbour electrically, moving it in the list next to the neighbour
// so every other part keeps its place there; false when it has none.
auto movePart(FeedChain& chain, std::uint64_t id, int step) -> bool;
// ↑ (step -1, toward the antenna) and ↓ (+1, toward the radio) on the Feed page: swaps with the
// neighbour at the same place (movePart) while there is one; a part already first (↑) or last
// (↓) at its place moves to the neighbouring place instead, landing last there going toward the
// antenna and first going toward the radio. The places run Feedpoint, each distance along the
// line that a part occupies (where a line of some length can hold it), Radio; with no line,
// Feedpoint and Radio are neighbours. False when the part is first at the feedpoint end (↑) or
// last at the radio end (↓), the only places it cannot go further.
auto stepPart(FeedChain& chain, std::uint64_t id, int step) -> bool;
[[nodiscard]] auto canStepPart(const FeedChain& chain, std::uint64_t id, int step) -> bool;
// Puts a part right after the part with this id, at its place (its end, or its distance); with
// none, last at the feedpoint end. Its index in match.
auto insertPart(FeedChain& chain, std::optional<std::uint64_t> after, MatchElement element)
    -> std::size_t;
auto removePart(FeedChain& chain, std::uint64_t id) -> bool;
// Moves the part to another place, next to the line there: last at the feedpoint end, first at
// the radio end, and along the line at the distance it had (or 0), after the parts already
// there. False when it is there already.
auto setPartPlace(FeedChain& chain, std::uint64_t id, MatchPlace place) -> bool;
// How far along the main line a part along it can be dragged: from its neighbour toward the
// antenna (or 0) to its neighbour toward the radio (or the line's end), by their distances, so
// parts never cross. Nothing for a part not along the line, a chain without a line of some
// length, or a part whose neighbour toward the antenna is past the line's end.
[[nodiscard]] auto positionLimits(const FeedChain& chain, std::uint64_t id)
    -> std::optional<std::pair<double, double>>;
// Puts a part along the line at this distance, in the unit it is written in. At its neighbour's
// distance list order breaks the tie: where that would put it on the neighbour's other side, the
// part (only it) moves in the list next to the neighbour, on the side it was on, so the electrical
// order stays as it was. False for a part not along the line.
auto setPartDistance(FeedChain& chain, std::uint64_t id, double meters) -> bool;
// What a drag on the Smith chart writes, rounded to what the deck and the chart then show: a
// length or distance to 0.01 ft (in feet) or 0.001 m, a part's value to 4 significant digits.
// Values typed on the Feed page are kept exactly as typed; only a drag rounds.
[[nodiscard]] auto roundedLength(double meters, bool inFeet) -> double;
[[nodiscard]] auto roundedValue(double value) -> double;
// The part with the field a value drag changes rounded: a line's or stub's length, else its
// value.
[[nodiscard]] auto roundedForDrag(MatchElement element) -> MatchElement;
// A chain has one balun at most.
[[nodiscard]] auto canAddBalun(const FeedChain& chain) -> bool;
// The part an edit changed, when exactly one did, kept by id: as a Smith chart drag changes one.
[[nodiscard]] auto changedPart(const FeedChain& before, const FeedChain& after)
    -> std::optional<std::uint64_t>;

// Gives target the ids of source's parts, matched in electrical order, when the two chains are
// the same network (==); true when any id changed. Two reads of one deck give equal chains with
// different ids: this keeps one set of identities across them.
auto adoptPartIds(FeedChain& target, const FeedChain& source) -> bool;

// "L", "C", "R", "T", "B", "OS", "SS", "TL": a part's family as its label starts.
[[nodiscard]] auto partLabelPrefix(MatchKind kind) -> std::string;
// Each part's label, by its index in match: its family and its number in electrical order
// counting every part, the balun included (B1 L2 C3 OS4). The main line has none.
[[nodiscard]] auto partLabels(const FeedChain& chain) -> std::vector<std::string>;

}
