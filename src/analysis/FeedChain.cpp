#include "analysis/FeedChain.h"

#include "analysis/MatchNetwork.h"
#include "analysis/SmithChart.h"
#include "analysis/TransmissionLine.h"
#include "model/FeedChainEdit.h"

#include <algorithm>
#include <cmath>

namespace necwb::analysis {

auto electricalSequence(const model::FeedChain& chain) -> std::vector<ChainStep>
{
    std::vector<ChainStep> steps;
    const auto length = model::lineLength(chain);
    auto cut = 0.0;
    auto sliced = false;
    auto lineDone = false;
    // The line from the last cut to here.
    const auto sliceTo = [&](double to) {
        if (!chain.line || to <= cut) return;
        steps.push_back({ChainStep::Kind::Slice, 0, cut, to});
        cut = to;
        sliced = true;
    };
    // The rest of the line, and a line that gave no slice yet still appears once.
    const auto finishLine = [&] {
        sliceTo(length);
        if (chain.line && !sliced) steps.push_back({ChainStep::Kind::Slice, 0, cut, cut});
        lineDone = true;
    };
    for (const auto index : model::electricalOrder(chain)) {
        const auto& part = chain.match[index];
        if (part.place == model::MatchPlace::Along) sliceTo(model::effectiveDistance(chain, part));
        else if (part.place == model::MatchPlace::Radio && !lineDone) finishLine();
        steps.push_back({ChainStep::Kind::Part, index, 0.0, 0.0});
    }
    if (!lineDone) finishLine();
    return steps;
}

auto networkRows(const model::FeedChain& chain, std::optional<bool> inFeet) -> std::vector<NetworkRow>
{
    const auto labels = model::partLabels(chain);
    const auto warnings = model::partWarnings(chain, inFeet);
    std::vector<NetworkRow> rows;
    const auto end = [](NetworkRow::Kind kind) {
        NetworkRow row;
        row.kind = kind;
        return row;
    };
    rows.push_back(end(NetworkRow::Kind::Antenna));
    for (const auto& step : electricalSequence(chain)) {
        if (step.kind == ChainStep::Kind::Slice) {
            auto slice = end(NetworkRow::Kind::Slice);
            slice.fromMeters = step.fromMeters;
            slice.toMeters = step.toMeters;
            rows.push_back(std::move(slice));
            continue;
        }
        auto row = end(NetworkRow::Kind::Part);
        row.index = step.index;
        row.label = labels[step.index];
        const auto warning = std::ranges::find(warnings, step.index, &model::PartWarning::index);
        if (warning != warnings.end()) row.warning = warning->message;
        rows.push_back(std::move(row));
    }
    rows.push_back(end(NetworkRow::Kind::Radio));
    return rows;
}

auto balunPadImpedance(const model::FeedChain& chain, const model::MatchElement& balun,
    double referenceImpedanceOhms) -> double
{
    // The loss sits on the balun's radio side, matched to what it is meant to feed.
    const auto spec = chain.line ? lineSpec(*chain.line) : std::nullopt;
    return balun.place != model::MatchPlace::Radio && spec ? spec->characteristicImpedanceOhms
                                                           : referenceImpedanceOhms;
}

auto chainStepTwoPort(const model::FeedChain& chain, const ChainStep& step, double frequencyMHz,
    double referenceImpedanceOhms, double fraction) -> std::optional<TwoPort>
{
    if (step.kind == ChainStep::Kind::Slice) {
        const auto spec = chain.line ? lineSpec(*chain.line) : std::nullopt;
        if (!spec) return std::nullopt;
        return lineTwoPort(*spec, (step.toMeters - step.fromMeters) * fraction, frequencyMHz);
    }
    if (step.index >= chain.match.size()) return std::nullopt;
    const auto& part = chain.match[step.index];
    // A part the deck gives an unusable value cannot be worked out, nor the chain through it.
    if (model::partProblem(part)) return std::nullopt;
    if (part.kind != model::MatchKind::Balun)
        return matchElementTwoPort(part, frequencyMHz, fraction);
    if (!(part.value > 0.0)) return std::nullopt;
    return cascade(matchedPad(part.lossDb * fraction,
                       balunPadImpedance(chain, part, referenceImpedanceOhms)),
        idealTransformer(std::pow(part.value, fraction)));
}

auto chainPath(const model::FeedChain& chain, double frequencyMHz,
    double referenceImpedanceOhms, std::complex<double> feedpointImpedance, int samples)
    -> std::vector<ChainPathSegment>
{
    std::vector<ChainPathSegment> path;
    auto at = feedpointImpedance;
    samples = std::max(samples, 2);
    for (const auto& step : electricalSequence(chain)) {
        ChainPathSegment segment{step, {at}};
        for (auto sample = 1; sample <= samples; ++sample) {
            const auto fraction = static_cast<double>(sample) / samples;
            const auto network = chainStepTwoPort(chain, step, frequencyMHz,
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
    const auto steps = electricalSequence(chain);
    for (auto step = steps.rbegin(); step != steps.rend(); ++step) {
        const auto two = chainStepTwoPort(chain, *step, frequencyMHz, referenceImpedanceOhms);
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
    if (!atRadio()) return finiteImpedance(impedance);
    return finiteImpedance(impedanceAtPlane(*chain, frequencyMHz, referenceImpedanceOhms,
        impedance, ReferencePlane::Feedpoint, ReferencePlane::Radio));
}

auto FeedPlanes::measured(double frequencyMHz, double referenceImpedanceOhms,
    std::complex<double> impedance) const -> std::optional<std::complex<double>>
{
    if (!hasChain()) return finiteImpedance(impedance);
    return finiteImpedance(impedanceAtPlane(*chain, frequencyMHz, referenceImpedanceOhms,
        impedance, measuredAt, shown));
}

}
