#pragma once

#include <complex>
#include <optional>

namespace necwb::analysis {

// Reflection at a load of impedance Z on a line of reference impedance Z0:
// Γ = (Z − Z0) / (Z + Z0). The Smith chart plots Γ; SWR and return loss follow from |Γ|.

// Nothing when Z0 is not positive or Z = −Z0, where Γ has no finite value.
[[nodiscard]] auto reflectionCoefficient(std::complex<double> impedance,
    double referenceImpedance) -> std::optional<std::complex<double>>;
// Z = Z0 (1 + Γ) / (1 − Γ). Nothing for Γ = 1 (an open) or a Z0 that is not positive.
[[nodiscard]] auto impedanceFromReflection(std::complex<double> reflection,
    double referenceImpedance) -> std::optional<std::complex<double>>;
// (1 + |Γ|) / (1 − |Γ|); infinite for |Γ| ≥ 1, which a passive load never reaches but a
// negative resistance does.
[[nodiscard]] auto swrFromReflection(double magnitude) -> double;
// −20 log10 |Γ| in dB: infinite for a match, 0 for a full reflection, negative for |Γ| > 1.
[[nodiscard]] auto returnLossDb(double magnitude) -> double;

// Everything the Smith chart reads out for one impedance.
struct ReflectionValues {
    std::complex<double> reflection;
    double magnitude{};
    double angleDegrees{};
    double swr{};
    double returnLossDb{};
};
[[nodiscard]] auto reflectionValues(std::complex<double> impedance, double referenceImpedance)
    -> std::optional<ReflectionValues>;

// A circle in the Γ plane, the chart's unit circle being |Γ| = 1.
struct SmithCircle {
    double centerReal{};
    double centerImaginary{};
    double radius{};
};
// Every impedance with normalized resistance r (r ≥ 0).
[[nodiscard]] auto constantResistanceCircle(double normalizedResistance) -> SmithCircle;
// Every impedance with normalized reactance x (x ≠ 0); only its arc inside the chart is drawn.
[[nodiscard]] auto constantReactanceCircle(double normalizedReactance) -> SmithCircle;
// |Γ| of a given SWR (≥ 1), the radius of its circle about the centre.
[[nodiscard]] auto reflectionMagnitudeForSwr(double swr) -> double;

}
