#include "model/FeedChainEdit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace necwb::model {

auto partIndex(const FeedChain& chain, std::uint64_t id) -> std::optional<std::size_t>
{
    const auto found = std::ranges::find(chain.match, id, &MatchElement::id);
    if (found == chain.match.end()) return std::nullopt;
    return static_cast<std::size_t>(found - chain.match.begin());
}

auto samePlace(const MatchElement& first, const MatchElement& second) -> bool
{
    return first.place == second.place
        && (first.place != MatchPlace::Along || first.distanceMeters == second.distanceMeters);
}

auto moveNeighbour(const FeedChain& chain, std::uint64_t id, int step)
    -> std::optional<std::size_t>
{
    const auto index = partIndex(chain, id);
    if (!index || (step != -1 && step != 1)) return std::nullopt;
    const auto order = electricalOrder(chain);
    const auto at = static_cast<std::ptrdiff_t>(std::ranges::find(order, *index) - order.begin());
    const auto other = at + step;
    if (other < 0 || other >= static_cast<std::ptrdiff_t>(order.size())) return std::nullopt;
    const auto neighbour = order[static_cast<std::size_t>(other)];
    if (!samePlace(chain.match[*index], chain.match[neighbour])) return std::nullopt;
    return neighbour;
}

auto movePart(FeedChain& chain, std::uint64_t id, int step) -> bool
{
    const auto neighbour = moveNeighbour(chain, id, step);
    if (!neighbour) return false;
    // Taken out and put back just before (or after) its neighbour: no part of that place is
    // listed between them, so this swaps the two electrically, and every other part keeps its
    // place in the list, so the deck's other lines stay where they are.
    const auto neighbourId = chain.match[*neighbour].id;
    const auto index = *partIndex(chain, id);
    auto part = std::move(chain.match[index]);
    chain.match.erase(chain.match.begin() + static_cast<std::ptrdiff_t>(index));
    const auto at = *partIndex(chain, neighbourId) + (step > 0 ? 1 : 0);
    chain.match.insert(chain.match.begin() + static_cast<std::ptrdiff_t>(at), std::move(part));
    return true;
}

namespace {

// A stop on the way from the antenna to the radio: an end, or a distance along the line.
struct PlaceStop {
    MatchPlace place{MatchPlace::Feedpoint};
    double distanceMeters{};
    auto operator==(const PlaceStop&) const -> bool = default;
};

auto stopOf(const MatchElement& element) -> PlaceStop
{
    return {element.place, element.place == MatchPlace::Along ? element.distanceMeters : 0.0};
}

auto atStop(const MatchElement& element, const PlaceStop& stop) -> bool
{
    return stopOf(element) == stop;
}

// Feedpoint, the occupied distances the line can hold, ascending, and Radio; the part's own
// stop is always among them, so it can leave a place the line cannot hold.
auto placeStops(const FeedChain& chain, const MatchElement& part) -> std::vector<PlaceStop>
{
    std::vector<double> distances;
    const auto length = lineLength(chain);
    if (length > 0.0) {
        for (const auto& other : chain.match) {
            if (other.place == MatchPlace::Along && other.distanceMeters <= length)
                distances.push_back(other.distanceMeters);
        }
    }
    if (part.place == MatchPlace::Along) distances.push_back(part.distanceMeters);
    std::ranges::sort(distances);
    const auto [first, last] = std::ranges::unique(distances);
    distances.erase(first, last);
    std::vector<PlaceStop> stops{{MatchPlace::Feedpoint, 0.0}};
    for (const auto distance : distances) stops.push_back({MatchPlace::Along, distance});
    stops.push_back({MatchPlace::Radio, 0.0});
    return stops;
}

}

auto canStepPart(const FeedChain& chain, std::uint64_t id, int step) -> bool
{
    const auto index = partIndex(chain, id);
    if (!index || (step != -1 && step != 1)) return false;
    if (moveNeighbour(chain, id, step)) return true;
    const auto place = chain.match[*index].place;
    return step < 0 ? place != MatchPlace::Feedpoint : place != MatchPlace::Radio;
}

auto stepPart(FeedChain& chain, std::uint64_t id, int step) -> bool
{
    if (movePart(chain, id, step)) return true;
    if (!canStepPart(chain, id, step)) return false;
    const auto index = *partIndex(chain, id);
    auto part = chain.match[index];
    const auto stops = placeStops(chain, part);
    const auto here = std::ranges::find(stops, stopOf(part)) - stops.begin();
    const auto& target = stops[static_cast<std::size_t>(here + step)];
    // Its unit along the line: as the parts already there write their distance.
    if (target.place == MatchPlace::Along) {
        const auto there = std::ranges::find_if(chain.match,
            [&target](const auto& other) { return atStop(other, target); });
        if (there != chain.match.end()) part.distanceInFeet = there->distanceInFeet;
        part.distanceMeters = target.distanceMeters;
    }
    part.place = target.place;
    chain.match.erase(chain.match.begin() + static_cast<std::ptrdiff_t>(index));
    // Last at the new place going toward the antenna: after the last part listed there; first
    // going toward the radio: before the first. A place with no parts keeps its list position.
    auto at = std::min(index, chain.match.size());
    std::optional<std::size_t> firstThere;
    std::optional<std::size_t> lastThere;
    for (std::size_t other = 0; other < chain.match.size(); ++other) {
        if (!atStop(chain.match[other], target)) continue;
        if (!firstThere) firstThere = other;
        lastThere = other;
    }
    if (lastThere) at = step < 0 ? *lastThere + 1 : *firstThere;
    chain.match.insert(chain.match.begin() + static_cast<std::ptrdiff_t>(at), std::move(part));
    return true;
}

auto insertPart(FeedChain& chain, std::optional<std::uint64_t> after, MatchElement element)
    -> std::size_t
{
    const auto previous = after ? partIndex(chain, *after) : std::nullopt;
    std::size_t at = 0;
    if (previous) {
        const auto& before = chain.match[*previous];
        element.place = before.place;
        if (before.place == MatchPlace::Along) {
            element.distanceMeters = before.distanceMeters;
            element.distanceInFeet = before.distanceInFeet;
        }
        at = *previous + 1;
    } else {
        element.place = MatchPlace::Feedpoint;
        for (std::size_t index = 0; index < chain.match.size(); ++index) {
            if (chain.match[index].place == MatchPlace::Feedpoint) at = index + 1;
        }
    }
    chain.match.insert(chain.match.begin() + static_cast<std::ptrdiff_t>(at), std::move(element));
    return at;
}

auto removePart(FeedChain& chain, std::uint64_t id) -> bool
{
    const auto index = partIndex(chain, id);
    if (!index) return false;
    chain.match.erase(chain.match.begin() + static_cast<std::ptrdiff_t>(*index));
    return true;
}

auto setPartPlace(FeedChain& chain, std::uint64_t id, MatchPlace place) -> bool
{
    const auto index = partIndex(chain, id);
    if (!index || chain.match[*index].place == place) return false;
    auto element = chain.match[*index];
    element.place = place;
    chain.match.erase(chain.match.begin() + static_cast<std::ptrdiff_t>(*index));
    // Ahead of the first part of a later place in the list: last of its place, or for the
    // radio end, first of it.
    const auto rank = place == MatchPlace::Feedpoint ? 0 : 1;
    const auto next = std::ranges::find_if(chain.match,
        [rank](const auto& other) { return placeRank(other.place) > rank; });
    chain.match.insert(next, std::move(element));
    return true;
}

auto positionLimits(const FeedChain& chain, std::uint64_t id)
    -> std::optional<std::pair<double, double>>
{
    const auto index = partIndex(chain, id);
    const auto length = lineLength(chain);
    if (!index || chain.match[*index].place != MatchPlace::Along || !(length > 0.0))
        return std::nullopt;
    const auto order = electricalOrder(chain);
    const auto at = std::ranges::find(order, *index) - order.begin();
    auto lower = 0.0;
    auto upper = length;
    for (auto other = order.begin(); other != order.end(); ++other) {
        const auto& part = chain.match[*other];
        if (part.place != MatchPlace::Along || *other == *index) continue;
        if (other - order.begin() < at) lower = std::max(lower, part.distanceMeters);
        else upper = std::min(upper, part.distanceMeters);
    }
    // The parts before it are past the end: it cannot be put among them on the line.
    if (lower > length) return std::nullopt;
    return std::pair{lower, std::max(lower, upper)};
}

auto setPartDistance(FeedChain& chain, std::uint64_t id, double meters) -> bool
{
    const auto index = partIndex(chain, id);
    if (!index || chain.match[*index].place != MatchPlace::Along) return false;
    const auto order = electricalOrder(chain);
    const auto at = static_cast<std::size_t>(std::ranges::find(order, *index) - order.begin());
    chain.match[*index].distanceMeters = meters;
    // A neighbour now at the same distance whose list order would put the part on its other
    // side: the part goes next to it in the list, on its own side.
    const auto tied = [&](std::size_t neighbour) {
        const auto& other = chain.match[neighbour];
        return other.place == MatchPlace::Along && other.distanceMeters == meters;
    };
    const auto moveNextTo = [&](std::size_t neighbour, bool after) {
        const auto neighbourId = chain.match[neighbour].id;
        auto part = std::move(chain.match[*index]);
        chain.match.erase(chain.match.begin() + static_cast<std::ptrdiff_t>(*index));
        const auto to = *partIndex(chain, neighbourId) + (after ? 1 : 0);
        chain.match.insert(chain.match.begin() + static_cast<std::ptrdiff_t>(to), std::move(part));
    };
    if (at > 0 && tied(order[at - 1]) && order[at - 1] > *index) moveNextTo(order[at - 1], true);
    else if (at + 1 < order.size() && tied(order[at + 1]) && order[at + 1] < *index)
        moveNextTo(order[at + 1], false);
    return true;
}

auto roundedLength(double meters, bool inFeet) -> double
{
    constexpr auto FootMeters = 0.3048;
    if (!std::isfinite(meters)) return meters;
    // Hundredths of a foot, or millimetres, counted whole.
    return inFeet ? std::round(meters / FootMeters * 100.0) / 100.0 * FootMeters
                  : std::round(meters * 1000.0) / 1000.0;
}

auto roundedValue(double value) -> double
{
    if (!std::isfinite(value) || value == 0.0) return value;
    // Through its decimal text, so 51.23 pF stays 51.23 pF and not a binary neighbour of it.
    std::array<char, 32> text{};
    std::snprintf(text.data(), text.size(), "%.4g", value);
    return std::strtod(text.data(), nullptr);
}

auto roundedForDrag(MatchElement element) -> MatchElement
{
    if (isLineElement(element.kind))
        element.line.lengthMeters = roundedLength(element.line.lengthMeters, element.line.lengthInFeet);
    else
        element.value = roundedValue(element.value);
    return element;
}

auto canAddBalun(const FeedChain& chain) -> bool
{
    return !balunIndex(chain);
}

auto changedPart(const FeedChain& before, const FeedChain& after) -> std::optional<std::uint64_t>
{
    std::optional<std::uint64_t> changed;
    for (const auto& part : after.match) {
        const auto was = partIndex(before, part.id);
        if (was && before.match[*was] == part) continue;
        if (changed) return std::nullopt;
        changed = part.id;
    }
    return changed;
}

auto adoptPartIds(FeedChain& target, const FeedChain& source) -> bool
{
    if (!(target == source)) return false;
    const auto to = electricalOrder(target);
    const auto from = electricalOrder(source);
    auto changed = false;
    for (std::size_t index = 0; index < to.size(); ++index) {
        auto& id = target.match[to[index]].id;
        changed = changed || id != source.match[from[index]].id;
        id = source.match[from[index]].id;
    }
    return changed;
}

auto partLabelPrefix(MatchKind kind) -> std::string
{
    switch (kind) {
    case MatchKind::SeriesInductor:
    case MatchKind::ShuntInductor: return "L";
    case MatchKind::SeriesCapacitor:
    case MatchKind::ShuntCapacitor: return "C";
    case MatchKind::SeriesResistor:
    case MatchKind::ShuntResistor: return "R";
    case MatchKind::Transformer: return "T";
    case MatchKind::Balun: return "B";
    case MatchKind::OpenStub: return "OS";
    case MatchKind::ShortStub: return "SS";
    case MatchKind::SeriesLine: return "TL";
    }
    return "P";
}

auto partLabels(const FeedChain& chain) -> std::vector<std::string>
{
    std::vector<std::string> labels(chain.match.size());
    auto number = 0;
    for (const auto index : electricalOrder(chain))
        labels[index] = partLabelPrefix(chain.match[index].kind) + std::to_string(++number);
    return labels;
}

}
