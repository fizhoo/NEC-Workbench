#include "analysis/FeedChain.h"

#include "analysis/MatchNetwork.h"
#include "analysis/TransmissionLine.h"

#include <algorithm>
#include <cmath>

namespace necwb::analysis {

auto chainParts(const model::FeedChain& chain) -> std::vector<ChainPart>
{
    std::vector<ChainPart> parts;
    const auto matchAt = [&](model::MatchPlace place) {
        for (std::size_t index = 0; index < chain.match.size(); ++index) {
            if (chain.match[index].place == place) parts.push_back({ChainPart::Kind::Match, index});
        }
    };
    const auto balunAt = [&](model::BalunPlace place) {
        if (chain.balun && chain.balun->place == place) parts.push_back({ChainPart::Kind::Balun, 0});
    };
    matchAt(model::MatchPlace::Feedpoint);
    balunAt(model::BalunPlace::Feedpoint);
    if (chain.line) parts.push_back({ChainPart::Kind::Line, 0});
    balunAt(model::BalunPlace::Radio);
    matchAt(model::MatchPlace::Radio);
    return parts;
}

auto chainPartTwoPort(const model::FeedChain& chain, const ChainPart& part, double frequencyMHz,
    double referenceImpedanceOhms, double fraction) -> std::optional<TwoPort>
{
    switch (part.kind) {
    case ChainPart::Kind::Match:
        if (part.index >= chain.match.size()) return std::nullopt;
        return matchElementTwoPort(chain.match[part.index], frequencyMHz, fraction);
    case ChainPart::Kind::Line: {
        const auto spec = chain.line ? lineSpec(*chain.line) : std::nullopt;
        if (!spec) return std::nullopt;
        return lineTwoPort(*spec, chain.line->lengthMeters * fraction, frequencyMHz);
    }
    case ChainPart::Kind::Balun: {
        if (!chain.balun || !(chain.balun->ratio > 0.0)) return std::nullopt;
        const auto& balun = *chain.balun;
        // The loss sits on the balun's radio side, matched to what it is meant to feed.
        const auto spec = chain.line ? lineSpec(*chain.line) : std::nullopt;
        const auto padImpedance = balun.place == model::BalunPlace::Feedpoint && spec
            ? spec->characteristicImpedanceOhms : referenceImpedanceOhms;
        return cascade(matchedPad(balun.lossDb * fraction, padImpedance),
            idealTransformer(std::pow(balun.ratio, fraction)));
    }
    }
    return std::nullopt;
}

auto chainPath(const model::FeedChain& chain, double frequencyMHz,
    double referenceImpedanceOhms, std::complex<double> feedpointImpedance, int samples)
    -> std::vector<ChainPathSegment>
{
    std::vector<ChainPathSegment> path;
    auto at = feedpointImpedance;
    samples = std::max(samples, 2);
    for (const auto& part : chainParts(chain)) {
        ChainPathSegment segment{part, {at}};
        for (auto step = 1; step <= samples; ++step) {
            const auto fraction = static_cast<double>(step) / samples;
            const auto network = chainPartTwoPort(chain, part, frequencyMHz,
                referenceImpedanceOhms, fraction);
            const auto impedance = network ? inputImpedance(*network, at) : std::nullopt;
            if (!impedance) return path;
            segment.impedances.push_back(*impedance);
        }
        at = segment.impedances.back();
        path.push_back(std::move(segment));
    }
    return path;
}

auto feedChainTwoPort(const model::FeedChain& chain, double frequencyMHz,
    double referenceImpedanceOhms) -> std::optional<TwoPort>
{
    // From the radio toward the feedpoint.
    TwoPort network;
    const auto parts = chainParts(chain);
    for (auto part = parts.rbegin(); part != parts.rend(); ++part) {
        const auto two = chainPartTwoPort(chain, *part, frequencyMHz, referenceImpedanceOhms);
        if (!two) return std::nullopt;
        network = cascade(network, *two);
    }
    return network;
}

auto impedanceAtPlane(const model::FeedChain& chain, double frequencyMHz,
    double referenceImpedanceOhms, std::complex<double> impedance, ReferencePlane from,
    ReferencePlane to) -> std::optional<std::complex<double>>
{
    if (from == to) return impedance;
    const auto network = feedChainTwoPort(chain, frequencyMHz, referenceImpedanceOhms);
    if (!network) return std::nullopt;
    return to == ReferencePlane::Radio ? inputImpedance(*network, impedance)
                                       : loadImpedance(*network, impedance);
}

auto feedChainLossDb(const model::FeedChain& chain, double frequencyMHz,
    double referenceImpedanceOhms, std::complex<double> feedpointImpedance)
    -> std::optional<double>
{
    const auto network = feedChainTwoPort(chain, frequencyMHz, referenceImpedanceOhms);
    return network ? powerLossDb(*network, feedpointImpedance) : std::nullopt;
}

auto fedSource(const model::FeedChain& chain, std::span<const FeedpointResult> feedpoints)
    -> std::optional<std::pair<int, int>>
{
    std::optional<std::pair<int, int>> lowest;
    for (const auto& point : feedpoints) {
        const std::pair source{point.wireTag, point.segment};
        if (chain.source == source) return source;
        if (!lowest || source < *lowest) lowest = source;
    }
    return lowest;
}

auto FeedPlanes::model(double frequencyMHz, double referenceImpedanceOhms,
    std::complex<double> impedance) const -> std::optional<std::complex<double>>
{
    if (!atRadio()) return impedance;
    return impedanceAtPlane(*chain, frequencyMHz, referenceImpedanceOhms, impedance,
        ReferencePlane::Feedpoint, ReferencePlane::Radio);
}

auto FeedPlanes::measured(double frequencyMHz, double referenceImpedanceOhms,
    std::complex<double> impedance) const -> std::optional<std::complex<double>>
{
    if (!hasChain()) return impedance;
    return impedanceAtPlane(*chain, frequencyMHz, referenceImpedanceOhms, impedance, measuredAt,
        shown);
}

}
