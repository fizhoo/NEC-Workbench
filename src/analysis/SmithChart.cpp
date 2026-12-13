#include "analysis/SmithChart.h"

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

auto impedanceFromReflection(std::complex<double> reflection, double referenceImpedance)
    -> std::optional<std::complex<double>>
{
    if (!(referenceImpedance > 0.0)) return std::nullopt;
    const auto denominator = 1.0 - reflection;
    if (std::abs(denominator) == 0.0) return std::nullopt;
    return referenceImpedance * (1.0 + reflection) / denominator;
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

}
