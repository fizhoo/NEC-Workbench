#include "analysis/TwoPort.h"

#include <cmath>
#include <numbers>

namespace necwb::analysis {
namespace {

auto finite(std::complex<double> value) -> bool
{
    return std::isfinite(value.real()) && std::isfinite(value.imag());
}

auto quotient(std::complex<double> numerator, std::complex<double> denominator)
    -> std::optional<std::complex<double>>
{
    if (std::abs(denominator) == 0.0) return std::nullopt;
    const auto value = numerator / denominator;
    return finite(value) ? std::optional{value} : std::nullopt;
}

}

auto cascade(const TwoPort& first, const TwoPort& second) -> TwoPort
{
    return {first.a * second.a + first.b * second.c, first.a * second.b + first.b * second.d,
        first.c * second.a + first.d * second.c, first.c * second.b + first.d * second.d};
}

auto inputImpedance(const TwoPort& network, std::complex<double> load)
    -> std::optional<std::complex<double>>
{
    return quotient(network.a * load + network.b, network.c * load + network.d);
}

auto loadImpedance(const TwoPort& network, std::complex<double> input)
    -> std::optional<std::complex<double>>
{
    // A singular network (one that shorts or opens the line) gives the same input for every
    // load, so no load can be found from it.
    if (std::abs(network.a * network.d - network.b * network.c) == 0.0) return std::nullopt;
    return quotient(network.d * input - network.b, network.a - network.c * input);
}

auto powerLossDb(const TwoPort& network, std::complex<double> load) -> std::optional<double>
{
    // One ampere into the load.
    const auto voltage = network.a * load + network.b;
    const auto current = network.c * load + network.d;
    const auto input = (voltage * std::conj(current)).real();
    const auto delivered = load.real();
    if (!(delivered > 0.0) || !(input > 0.0)) return std::nullopt;
    const auto loss = 10.0 * std::log10(input / delivered);
    return std::isfinite(loss) ? std::optional{loss} : std::nullopt;
}

auto idealTransformer(double impedanceRatio) -> TwoPort
{
    const auto turns = std::sqrt(impedanceRatio);
    return {1.0 / turns, 0.0, 0.0, turns};
}

auto matchedPad(double lossDb, double impedanceOhms) -> TwoPort
{
    const auto nepers = lossDb * std::numbers::ln10 / 20.0;
    return {std::cosh(nepers), impedanceOhms * std::sinh(nepers),
        std::sinh(nepers) / impedanceOhms, std::cosh(nepers)};
}

}
