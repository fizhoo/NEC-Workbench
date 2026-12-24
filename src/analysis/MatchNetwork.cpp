#include "analysis/MatchNetwork.h"

#include "analysis/FeedChain.h"
#include "analysis/SmithChart.h"
#include "analysis/TransmissionLine.h"
#include "model/FeedChainEdit.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace necwb::analysis {
namespace {

constexpr auto SpeedOfLight = 299'792'458.0;

auto omega(double frequencyMHz) -> double
{
    return 2.0 * std::numbers::pi * frequencyMHz * 1.0e6;
}

auto series(std::complex<double> impedance) -> TwoPort
{
    return {1.0, impedance, 0.0, 1.0};
}

auto shunt(std::complex<double> admittance) -> TwoPort
{
    return {1.0, 0.0, admittance, 1.0};
}

// An inductor's or capacitor's impedance, its Q as a series resistance.
auto reactive(double reactance, std::optional<double> q) -> std::complex<double>
{
    return {q ? std::abs(reactance) / *q : 0.0, reactance};
}

// A stub as a shunt two-port, its admittance scaled by fraction. An open stub's admittance
// is C/A of its line, a shorted one's D/B: both stay defined down to length 0, where the open
// stub adds nothing and the shorted one shorts the line (A or B of zero gives an infinite
// admittance). A short is kept as the chain matrix's limit, {0, 0, 1, 0}, so the impedance
// beyond it is 0 whatever it is loaded with.
auto stubTwoPort(const model::MatchElement& element, const LineSpec& spec, double frequencyMHz,
    double fraction) -> TwoPort
{
    if (fraction == 0.0) return {};
    const auto line = lineTwoPort(spec, element.line.lengthMeters, frequencyMHz);
    const auto shorted = element.kind == model::MatchKind::ShortStub;
    const auto numerator = shorted ? line.d : line.c;
    const auto denominator = shorted ? line.b : line.a;
    const auto admittance = fraction * numerator / denominator;
    if (std::abs(denominator) == 0.0 || !std::isfinite(std::abs(admittance)))
        return {0.0, 0.0, 1.0, 0.0};
    return shunt(admittance);
}

// The phase constant of a line: radians per meter.
auto phaseConstant(const LineSpec& spec, double frequencyMHz) -> double
{
    return omega(frequencyMHz) / (spec.velocityFactor * SpeedOfLight);
}

// The length among electrical length + k half wavelengths nearest the present one.
auto nearestLength(double electricalRadians, double beta, double present) -> double
{
    const auto halfWave = std::numbers::pi / beta;
    auto length = std::fmod(electricalRadians / beta, halfWave);
    if (length < 0.0) length += halfWave;
    const auto turns = std::round((present - length) / halfWave);
    return length + std::max(0.0, turns) * halfWave;
}

auto positive(double value) -> std::optional<double>
{
    return value > 0.0 && std::isfinite(value) ? std::optional{value} : std::nullopt;
}

}

auto matchElementTwoPort(const model::MatchElement& element, double frequencyMHz,
    double fraction) -> std::optional<TwoPort>
{
    using model::MatchKind;
    if (element.q && !(*element.q > 0.0)) return std::nullopt;
    const auto w = omega(frequencyMHz);
    if (model::isLineElement(element.kind)) {
        const auto spec = lineSpec(element.line);
        if (!spec || element.line.lengthMeters < 0.0) return std::nullopt;
        if (element.kind == MatchKind::SeriesLine)
            return lineTwoPort(*spec, element.line.lengthMeters * fraction, frequencyMHz);
        return stubTwoPort(element, *spec, frequencyMHz, fraction);
    }
    if (!(element.value > 0.0) || !std::isfinite(element.value)) return std::nullopt;
    switch (element.kind) {
    case MatchKind::SeriesInductor:
        return series(fraction * reactive(w * element.value, element.q));
    case MatchKind::ShuntInductor:
        return shunt(fraction / reactive(w * element.value, element.q));
    case MatchKind::SeriesCapacitor:
        return series(fraction * reactive(-1.0 / (w * element.value), element.q));
    case MatchKind::ShuntCapacitor:
        return shunt(fraction / reactive(-1.0 / (w * element.value), element.q));
    case MatchKind::SeriesResistor: return series(fraction * element.value);
    case MatchKind::ShuntResistor: return shunt(fraction / element.value);
    case MatchKind::Transformer: return idealTransformer(std::pow(element.value, fraction));
    default: return std::nullopt;
    }
}

auto elementForImpedance(const model::MatchElement& element, double frequencyMHz,
    std::complex<double> before, std::complex<double> target) -> std::optional<model::MatchElement>
{
    using model::MatchKind;
    if (std::abs(before) == 0.0 || std::abs(target) == 0.0) return std::nullopt;
    const auto w = omega(frequencyMHz);
    const auto addedImpedance = target - before;
    const auto addedAdmittance = 1.0 / target - 1.0 / before;
    std::optional<double> value;
    switch (element.kind) {
    case MatchKind::SeriesInductor: value = positive(addedImpedance.imag() / w); break;
    case MatchKind::ShuntInductor: value = positive(-1.0 / (w * addedAdmittance.imag())); break;
    case MatchKind::SeriesCapacitor: value = positive(-1.0 / (w * addedImpedance.imag())); break;
    case MatchKind::ShuntCapacitor: value = positive(addedAdmittance.imag() / w); break;
    case MatchKind::SeriesResistor: value = positive(addedImpedance.real()); break;
    case MatchKind::ShuntResistor: value = positive(1.0 / addedAdmittance.real()); break;
    case MatchKind::Transformer: value = positive(std::abs(before) / std::abs(target)); break;
    // The balun is set on the Feed page, not dragged.
    case MatchKind::Balun: return std::nullopt;
    case MatchKind::SeriesLine:
    case MatchKind::OpenStub:
    case MatchKind::ShortStub: {
        const auto spec = lineSpec(element.line);
        if (!spec) return std::nullopt;
        const auto z0 = spec->characteristicImpedanceOhms;
        const auto beta = phaseConstant(*spec, frequencyMHz);
        double electrical{};
        if (element.kind == MatchKind::SeriesLine) {
            // Toward the radio Γ turns clockwise by 2βl about the line's Z0.
            const auto from = std::arg((before - z0) / (before + z0));
            const auto to = std::arg((target - z0) / (target + z0));
            electrical = (from - to) / 2.0;
        } else {
            // A shorted stub's susceptance is −cot(βl)/Z0, an open one's tan(βl)/Z0.
            const auto normalized = addedAdmittance.imag() * z0;
            electrical = element.kind == MatchKind::ShortStub
                ? std::numbers::pi / 2.0 + std::atan(normalized)
                : std::atan(normalized);
        }
        auto changed = element;
        changed.line.lengthMeters = nearestLength(electrical, beta, element.line.lengthMeters);
        return changed;
    }
    }
    if (!value) return std::nullopt;
    auto changed = element;
    changed.value = *value;
    return changed;
}

auto positionTrack(const model::FeedChain& chain, std::uint64_t id, double frequencyMHz,
    double referenceImpedanceOhms, std::complex<double> feedpointImpedance)
    -> std::optional<PositionTrack>
{
    const auto limits = model::positionLimits(chain, id);
    const auto spec = chain.line ? lineSpec(*chain.line) : std::nullopt;
    if (!limits || !spec || !(frequencyMHz > 0.0)) return std::nullopt;
    PositionTrack track;
    track.fromMeters = limits->first;
    track.toMeters = limits->second;
    track.halfWaveMeters = std::numbers::pi / phaseConstant(*spec, frequencyMHz);
    track.line = *spec;
    track.frequencyMHz = frequencyMHz;
    track.referenceImpedanceOhms = referenceImpedanceOhms;
    // The part at the lower limit: the impedance reaching it there through every step before it.
    auto placed = chain;
    model::setPartDistance(placed, id, track.fromMeters);
    const auto index = model::partIndex(placed, id);
    auto at = feedpointImpedance;
    for (const auto& step : electricalSequence(placed)) {
        if (step.kind == ChainStep::Kind::Part && step.index == *index) break;
        const auto network = chainStepTwoPort(placed, step, frequencyMHz, referenceImpedanceOhms);
        const auto next = network ? inputImpedance(*network, at) : std::nullopt;
        if (!next) return std::nullopt;
        at = *next;
    }
    track.startImpedance = at;
    const auto span = track.toMeters - track.fromMeters;
    const auto samples = std::clamp(
        static_cast<int>(std::ceil(64.0 * span / track.halfWaveMeters)), 1, 200'000);
    for (auto sample = 0; sample <= samples; ++sample) {
        const auto meters = sample == samples
            ? track.toMeters : track.fromMeters + span * sample / samples;
        const auto reflection = trackReflection(track, meters);
        if (!reflection) return std::nullopt;
        track.distances.push_back(meters);
        track.reflections.push_back(*reflection);
    }
    return track;
}

auto trackReflection(const PositionTrack& track, double meters)
    -> std::optional<std::complex<double>>
{
    const auto impedance = inputImpedance(
        lineTwoPort(track.line, meters - track.fromMeters, track.frequencyMHz), track.startImpedance);
    if (!impedance) return std::nullopt;
    return reflectionCoefficient(*impedance, track.referenceImpedanceOhms);
}

auto projectPosition(const PositionTrack& track, double currentMeters,
    std::complex<double> pointer) -> double
{
    const auto current = std::clamp(currentMeters, track.fromMeters, track.toMeters);
    if (!(track.halfWaveMeters > 0.0) || track.toMeters <= track.fromMeters) return current;
    // A quarter wavelength each way, the line carried on past the limits: a pointer beyond a
    // limit finds its point there and the part stops at the limit, rather than finding a point
    // half a turn back within them.
    const auto reach = track.halfWaveMeters / 2.0;
    constexpr auto Samples = 128;
    auto best = current;
    auto bestDistance = std::numeric_limits<double>::infinity();
    std::optional<std::pair<double, std::complex<double>>> previous;
    for (auto sample = 0; sample <= Samples; ++sample) {
        const auto meters = current - reach + 2.0 * reach * sample / Samples;
        const auto reflection = trackReflection(track, meters);
        if (!reflection) {
            previous.reset();
            continue;
        }
        if (previous) {
            // The nearest point of this sample step, as a straight piece of the track.
            const auto [from, a] = *previous;
            const auto direction = *reflection - a;
            const auto length = std::norm(direction);
            const auto t = length > 0.0
                ? std::clamp(((pointer - a) * std::conj(direction)).real() / length, 0.0, 1.0) : 0.0;
            const auto distance = std::abs(a + t * direction - pointer);
            const auto at = from + t * (meters - from);
            // Of two as near, the one nearer where the part is.
            if (distance < bestDistance
                || (distance == bestDistance && std::abs(at - current) < std::abs(best - current))) {
                bestDistance = distance;
                best = at;
            }
        }
        previous = std::pair{meters, *reflection};
    }
    return std::clamp(best, track.fromMeters, track.toMeters);
}

auto positionSpan(const PositionTrack& track, double atMeters) -> double
{
    constexpr auto Samples = 64;
    auto lowest = std::complex<double>{std::numeric_limits<double>::infinity(),
        std::numeric_limits<double>::infinity()};
    auto highest = -lowest;
    for (auto sample = 0; sample <= Samples; ++sample) {
        const auto reflection
            = trackReflection(track, atMeters + track.halfWaveMeters * sample / Samples);
        if (!reflection) continue;
        lowest = {std::min(lowest.real(), reflection->real()), std::min(lowest.imag(), reflection->imag())};
        highest = {std::max(highest.real(), reflection->real()), std::max(highest.imag(), reflection->imag())};
    }
    if (!std::isfinite(lowest.real())) return 0.0;
    return std::max(highest.real() - lowest.real(), highest.imag() - lowest.imag());
}

}
