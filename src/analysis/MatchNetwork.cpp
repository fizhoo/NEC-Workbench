#include "analysis/MatchNetwork.h"

#include "analysis/TransmissionLine.h"

#include <cmath>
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

}
