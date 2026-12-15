#include "model/FeedChain.h"

#include <algorithm>
#include <array>
#include <cctype>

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
