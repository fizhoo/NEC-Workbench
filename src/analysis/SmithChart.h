#pragma once

#include <complex>
#include <optional>
#include <span>

namespace necwb::analysis {

// Reflection at a load of impedance Z on a line of reference impedance Z0:
// Γ = (Z − Z0) / (Z + Z0). The Smith chart plots Γ; SWR and return loss follow from |Γ|.

// Nothing when Z0 is not positive or Z = −Z0, where Γ has no finite value.
[[nodiscard]] auto reflectionCoefficient(std::complex<double> impedance,
    double referenceImpedance) -> std::optional<std::complex<double>>;
// The impedance when both its parts are finite, else nothing: every impedance a plot is given
// passes through this, so no renderer ever sees an infinity or a NaN.
[[nodiscard]] auto finiteImpedance(std::complex<double> impedance)
    -> std::optional<std::complex<double>>;
[[nodiscard]] auto finiteImpedance(std::optional<std::complex<double>> impedance)
    -> std::optional<std::complex<double>>;
// Z = Z0 (1 + Γ) / (1 − Γ). Nothing for Γ = 1 (an open), a Γ so near 1 that Z overflows, or a
// Z0 that is not positive.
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

// The part of the Γ plane the chart shows: its centre and a scale, 1 being the whole chart
// (|Γ| ≤ 1 fills the view) and higher values zooming in; the view shows Γ within 1/scale of
// its centre along the shorter side.
struct SmithView {
    std::complex<double> center;
    double scale{1.0};
};
inline constexpr double SmithMaxZoom = 50.0;
// Keeps the scale between the whole chart and SmithMaxZoom, and the view inside the whole
// chart's square, so it never shows more than the whole chart.
[[nodiscard]] auto clampSmithView(SmithView view) -> SmithView;
// The view around the reflections' bounding box with a margin of that fraction of its size on
// each side; a lone point or a tight cluster gets at least a small span, and reflections that
// fill the chart get the whole chart. No reflections: the whole chart.
[[nodiscard]] auto fitSmithView(std::span<const std::complex<double>> reflections,
    double margin = 0.1) -> SmithView;
// Zooms by a factor (above 1 in, below 1 out) keeping the anchor where it is on screen.
[[nodiscard]] auto zoomSmithView(SmithView view, std::complex<double> anchor, double factor)
    -> SmithView;
// The same view, to within a fraction of a pixel on any screen.
[[nodiscard]] auto sameSmithView(const SmithView& first, const SmithView& second) -> bool;

}
