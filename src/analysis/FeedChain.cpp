#include "analysis/FeedChain.h"

#include "analysis/TransmissionLine.h"

#include <algorithm>

namespace necwb::analysis {

auto feedChainTwoPort(const model::FeedChain& chain, double frequencyMHz,
    double referenceImpedanceOhms) -> std::optional<TwoPort>
{
    std::optional<LineSpec> spec;
    if (chain.line) {
        spec = lineSpec(*chain.line);
        if (!spec) return std::nullopt;
    }
    const auto line = spec ? lineTwoPort(*spec, chain.line->lengthMeters, frequencyMHz) : TwoPort{};
    if (!chain.balun) return line;
    const auto& balun = *chain.balun;
    // The loss sits on the balun's radio side, matched to what it is meant to feed.
    const auto padImpedance = balun.place == model::BalunPlace::Feedpoint && spec
        ? spec->characteristicImpedanceOhms : referenceImpedanceOhms;
    const auto balunTwoPort = cascade(matchedPad(balun.lossDb, padImpedance),
        idealTransformer(balun.ratio));
    return balun.place == model::BalunPlace::Radio ? cascade(balunTwoPort, line)
                                                   : cascade(line, balunTwoPort);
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
