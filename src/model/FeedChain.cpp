#include "model/FeedChain.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cctype>
#include <sstream>

namespace necwb::model {
namespace {

// Nominal loss in dB/100 ft at 10 and 100 MHz:
// RG-58, RG-8X and RG-213: Belden 8240, 9258 and 8267 datasheets.
// LMR-400 and LMR-240: Times Microwave's 0.122290√f + 0.000260f and 0.242080√f + 0.000330f.
// 450 Ω window line: the ARRL Handbook's nominal figures, dry.
constexpr std::array presets{
    FeedLinePreset{"RG-58", "RG-58, 50 Ω, VF 0.66 (Belden 8240)", 50.0, 0.66,
        {10.0, 1.1}, {100.0, 3.8}},
    FeedLinePreset{"RG-8X", "RG-8X, 50 Ω, VF 0.82 (Belden 9258)", 50.0, 0.82,
        {10.0, 0.9}, {100.0, 3.1}},
    FeedLinePreset{"RG-213", "RG-213, 50 Ω, VF 0.66 (Belden 8267)", 50.0, 0.66,
        {10.0, 0.55}, {100.0, 1.9}},
    FeedLinePreset{"LMR-400", "LMR-400, 50 Ω, VF 0.85 (Times Microwave)", 50.0, 0.85,
        {10.0, 0.389315}, {100.0, 1.2489}},
    FeedLinePreset{"LMR-240", "LMR-240, 50 Ω, VF 0.84 (Times Microwave)", 50.0, 0.84,
        {10.0, 0.768824}, {100.0, 2.4538}},
    FeedLinePreset{"450-ladder", "450 Ω window line, VF 0.91 (dry)", 450.0, 0.91,
        {10.0, 0.08}, {100.0, 0.27}},
};

auto sameName(std::string_view first, std::string_view second) -> bool
{
    return std::ranges::equal(first, second, [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a))
            == std::tolower(static_cast<unsigned char>(b));
    });
}

}

auto isLineElement(MatchKind kind) -> bool
{
    return kind == MatchKind::SeriesLine || kind == MatchKind::OpenStub
        || kind == MatchKind::ShortStub;
}

auto isReactiveElement(MatchKind kind) -> bool
{
    return kind == MatchKind::SeriesInductor || kind == MatchKind::ShuntInductor
        || kind == MatchKind::SeriesCapacitor || kind == MatchKind::ShuntCapacitor;
}

auto newPartId() -> std::uint64_t
{
    static std::atomic<std::uint64_t> next{1};
    return next.fetch_add(1, std::memory_order_relaxed);
}

auto MatchElement::operator==(const MatchElement& other) const -> bool
{
    const auto along = place == MatchPlace::Along;
    return kind == other.kind && place == other.place && value == other.value && q == other.q
        && line == other.line && lossDb == other.lossDb
        && (!along || (distanceMeters == other.distanceMeters
                          && distanceInFeet == other.distanceInFeet));
}

auto FeedChain::operator==(const FeedChain& other) const -> bool
{
    if (line != other.line || source != other.source || match.size() != other.match.size())
        return false;
    const auto order = electricalOrder(*this);
    const auto otherOrder = electricalOrder(other);
    for (std::size_t index = 0; index < order.size(); ++index) {
        if (!(match[order[index]] == other.match[otherOrder[index]])) return false;
    }
    return true;
}

auto placeRank(MatchPlace place) -> int
{
    switch (place) {
    case MatchPlace::Feedpoint: return 0;
    case MatchPlace::Along: return 1;
    case MatchPlace::Radio: return 2;
    }
    return 0;
}

auto electricalOrder(const FeedChain& chain) -> std::vector<std::size_t>
{
    std::vector<std::size_t> order(chain.match.size());
    for (std::size_t index = 0; index < order.size(); ++index) order[index] = index;
    std::ranges::stable_sort(order, [&chain](std::size_t first, std::size_t second) {
        const auto& a = chain.match[first];
        const auto& b = chain.match[second];
        if (placeRank(a.place) != placeRank(b.place)) return placeRank(a.place) < placeRank(b.place);
        return a.place == MatchPlace::Along && a.distanceMeters < b.distanceMeters;
    });
    return order;
}

auto lineLength(const FeedChain& chain) -> double
{
    return chain.line ? std::max(0.0, chain.line->lengthMeters) : 0.0;
}

auto effectiveDistance(const FeedChain& chain, const MatchElement& element) -> double
{
    return std::clamp(element.distanceMeters, 0.0, lineLength(chain));
}

auto balunIndex(const FeedChain& chain) -> std::optional<std::size_t>
{
    for (auto index = chain.match.size(); index-- > 0;) {
        if (chain.match[index].kind == MatchKind::Balun) return index;
    }
    return std::nullopt;
}

auto findBalun(FeedChain& chain) -> MatchElement*
{
    const auto index = balunIndex(chain);
    return index ? &chain.match[*index] : nullptr;
}

auto findBalun(const FeedChain& chain) -> const MatchElement*
{
    const auto index = balunIndex(chain);
    return index ? &chain.match[*index] : nullptr;
}

auto makeBalun(double ratio, double lossDb, MatchPlace place) -> MatchElement
{
    MatchElement balun;
    balun.kind = MatchKind::Balun;
    balun.value = ratio;
    balun.lossDb = lossDb;
    balun.place = place;
    return balun;
}

auto partKindName(MatchKind kind) -> std::string_view
{
    switch (kind) {
    case MatchKind::SeriesInductor: return "Series L";
    case MatchKind::ShuntInductor: return "Shunt L";
    case MatchKind::SeriesCapacitor: return "Series C";
    case MatchKind::ShuntCapacitor: return "Shunt C";
    case MatchKind::SeriesResistor: return "Series R";
    case MatchKind::ShuntResistor: return "Shunt R";
    case MatchKind::Transformer: return "Transformer";
    case MatchKind::SeriesLine: return "Series line";
    case MatchKind::OpenStub: return "Open stub";
    case MatchKind::ShortStub: return "Shorted stub";
    case MatchKind::Balun: return "Balun";
    }
    return "Part";
}

namespace {

auto lengthText(double meters, bool feet) -> std::string
{
    std::ostringstream output;
    output.precision(6);
    output << (feet ? meters / 0.3048 : meters) << (feet ? " ft" : " m");
    return output.str();
}

}

auto partProblem(const MatchElement& element) -> std::optional<std::string>
{
    const auto above0 = [](double value) { return std::isfinite(value) && value > 0.0; };
    if (isLineElement(element.kind)) {
        const auto& line = element.line;
        if (!std::isfinite(line.lengthMeters) || line.lengthMeters < 0.0)
            return "its length must be 0 or more";
        if (line.type == CustomLineType) {
            if (!above0(line.characteristicImpedanceOhms)) return "its Z0 must be above 0 Ω";
            if (!above0(line.velocityFactor) || line.velocityFactor > 1.0)
                return "its VF must be above 0 and at most 1";
        }
        return std::nullopt;
    }
    const auto ratio = element.kind == MatchKind::Transformer || element.kind == MatchKind::Balun;
    if (!above0(element.value)) return ratio ? "its ratio must be above 0" : "its value must be above 0";
    if (element.q && !above0(*element.q)) return "its Q must be above 0, or left out for an ideal part";
    if (element.kind == MatchKind::Balun && (!std::isfinite(element.lossDb) || element.lossDb < 0.0))
        return "its loss must be 0 dB or more";
    return std::nullopt;
}

auto partWarnings(const FeedChain& chain, std::optional<bool> inFeet) -> std::vector<PartWarning>
{
    std::vector<PartWarning> warnings;
    const auto length = lineLength(chain);
    const auto feet = inFeet.value_or(chain.line && chain.line->lengthInFeet);
    for (std::size_t index = 0; index < chain.match.size(); ++index) {
        const auto& part = chain.match[index];
        if (const auto problem = partProblem(part)) {
            warnings.push_back({index, std::string(partKindName(part.kind)) + ": " + *problem
                    + "; the feed system cannot be worked out until it is"});
        }
        if (part.place != MatchPlace::Along) continue;
        const auto at = std::string(partKindName(part.kind)) + " at "
            + lengthText(part.distanceMeters, inFeet.value_or(part.distanceInFeet));
        if (length <= 0.0) {
            if (part.distanceMeters > 0.0 || !chain.line) {
                const auto why = chain.line ? " is on a line of length 0" : " has no line to sit on";
                warnings.push_back({index,
                    at + why + ": worked out at the feedpoint end, after the feedpoint parts"});
            }
        } else if (part.distanceMeters > length) {
            warnings.push_back({index, at + " is past the end of the " + lengthText(length, feet)
                    + " line: worked out at " + lengthText(length, feet)});
        }
    }
    return warnings;
}

auto feedLinePresets() -> std::span<const FeedLinePreset>
{
    return presets;
}

auto findFeedLinePreset(std::string_view name) -> const FeedLinePreset*
{
    const auto found = std::ranges::find_if(presets,
        [name](const auto& preset) { return sameName(preset.name, name); });
    return found == presets.end() ? nullptr : &*found;
}

}
