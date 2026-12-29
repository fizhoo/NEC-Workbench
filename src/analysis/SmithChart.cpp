#include "analysis/SmithChart.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace necwb::analysis {

auto reflectionCoefficient(std::complex<double> impedance, double referenceImpedance)
    -> std::optional<std::complex<double>>
{
    if (!(referenceImpedance > 0.0)) return std::nullopt;
    const auto denominator = impedance + referenceImpedance;
    if (std::abs(denominator) == 0.0) return std::nullopt;
    return (impedance - referenceImpedance) / denominator;
}

auto finiteImpedance(std::complex<double> impedance) -> std::optional<std::complex<double>>
{
    if (!std::isfinite(impedance.real()) || !std::isfinite(impedance.imag())) return std::nullopt;
    return impedance;
}

auto finiteImpedance(std::optional<std::complex<double>> impedance)
    -> std::optional<std::complex<double>>
{
    return impedance ? finiteImpedance(*impedance) : std::nullopt;
}

auto impedanceFromReflection(std::complex<double> reflection, double referenceImpedance)
    -> std::optional<std::complex<double>>
{
    if (!(referenceImpedance > 0.0)) return std::nullopt;
    const auto denominator = 1.0 - reflection;
    if (std::abs(denominator) == 0.0) return std::nullopt;
    const auto impedance = referenceImpedance * (1.0 + reflection) / denominator;
    // Γ a rounding error from 1 can overflow: such a point has no impedance to draw.
    return finiteImpedance(impedance);
}

auto swrFromReflection(double magnitude) -> double
{
    // A pure reactance can come out a rounding error inside the rim; it is a full reflection.
    constexpr auto fullReflection = 1.0 - 1.0e-12;
    if (!(magnitude < fullReflection)) return std::numeric_limits<double>::infinity();
    return (1.0 + magnitude) / (1.0 - magnitude);
}

auto returnLossDb(double magnitude) -> double
{
    if (!(magnitude > 0.0)) return std::numeric_limits<double>::infinity();
    return -20.0 * std::log10(magnitude);
}

auto reflectionValues(std::complex<double> impedance, double referenceImpedance)
    -> std::optional<ReflectionValues>
{
    const auto reflection = reflectionCoefficient(impedance, referenceImpedance);
    if (!reflection) return std::nullopt;
    const auto magnitude = std::abs(*reflection);
    return ReflectionValues{*reflection, magnitude,
        std::arg(*reflection) * 180.0 / std::numbers::pi, swrFromReflection(magnitude),
        returnLossDb(magnitude)};
}

auto constantResistanceCircle(double normalizedResistance) -> SmithCircle
{
    return {normalizedResistance / (1.0 + normalizedResistance), 0.0,
        1.0 / (1.0 + normalizedResistance)};
}

auto constantReactanceCircle(double normalizedReactance) -> SmithCircle
{
    return {1.0, 1.0 / normalizedReactance, 1.0 / std::abs(normalizedReactance)};
}

auto reflectionMagnitudeForSwr(double swr) -> double
{
    if (!(swr >= 1.0)) return 0.0;
    if (std::isinf(swr)) return 1.0;
    return (swr - 1.0) / (swr + 1.0);
}

auto clampSmithView(SmithView view) -> SmithView
{
    if (!std::isfinite(view.scale)) view.scale = 1.0;
    view.scale = std::clamp(view.scale, 1.0, SmithMaxZoom);
    const auto reach = 1.0 - 1.0 / view.scale;
    const auto clamp = [reach](double value) {
        return std::isfinite(value) ? std::clamp(value, -reach, reach) : 0.0;
    };
    view.center = {clamp(view.center.real()), clamp(view.center.imag())};
    return view;
}

auto fitSmithView(std::span<const std::complex<double>> reflections, double margin) -> SmithView
{
    // Half the side of the smallest view, so a lone point keeps its neighbourhood.
    constexpr auto MinimumHalfSpan = 0.03;
    auto low = std::complex<double>{std::numeric_limits<double>::infinity(),
        std::numeric_limits<double>::infinity()};
    auto high = -low;
    auto any = false;
    for (const auto reflection : reflections) {
        if (!std::isfinite(reflection.real()) || !std::isfinite(reflection.imag())) continue;
        low = {std::min(low.real(), reflection.real()), std::min(low.imag(), reflection.imag())};
        high = {std::max(high.real(), reflection.real()), std::max(high.imag(), reflection.imag())};
        any = true;
    }
    if (!any) return {};
    const auto halfSpan = std::max(MinimumHalfSpan,
        std::max(high.real() - low.real(), high.imag() - low.imag()) / 2.0 * (1.0 + 2.0 * margin));
    return clampSmithView({(low + high) / 2.0, 1.0 / halfSpan});
}

auto zoomSmithView(SmithView view, std::complex<double> anchor, double factor) -> SmithView
{
    view = clampSmithView(view);
    if (!(factor > 0.0) || !std::isfinite(factor)) return view;
    const auto scale = std::clamp(view.scale * factor, 1.0, SmithMaxZoom);
    return clampSmithView({anchor - (anchor - view.center) * (view.scale / scale), scale});
}

auto sameSmithView(const SmithView& first, const SmithView& second) -> bool
{
    constexpr auto Tolerance = 1.0e-6;
    return std::abs(first.scale - second.scale) <= Tolerance * std::max(first.scale, second.scale)
        && std::abs(first.center - second.center) <= Tolerance;
}

}
