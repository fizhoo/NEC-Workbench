#pragma once

#include <complex>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace necwb::analysis {

struct FeedpointResult {
    double frequencyMHz{};
    int wireTag{};
    int segment{};
    std::complex<double> voltage;
    std::complex<double> current;
    std::complex<double> impedance;
    double inputPowerWatts{};
    // Which of the deck's solves this comes from (analysis/SolveGroups.h); 0 unless the deck
    // solves again after changing the model.
    int solve{};
};

struct SegmentCurrentResult {
    double frequencyMHz{};
    int segment{};
    int wireTag{};
    double xWavelengths{};
    double yWavelengths{};
    double zWavelengths{};
    double lengthWavelengths{};
    std::complex<double> current;
    double magnitude{};
    double phaseDegrees{};
    // NEC's absolute segment number. `segment` counts within the tag, which cannot tell
    // apart wires that share a tag; this identifies the physical wire. 0 when unknown.
    int necSegment{};
    int solve{};
};

enum class PolarizationSense {
    Unknown,
    Linear,
    RightHand,
    LeftHand
};

enum class RadiationComponent {
    Total,
    Vertical,
    Horizontal,
    RightHandCircular,
    LeftHandCircular
};

enum class RadiationScale {
    Absolute,
    Normalized
};

enum class DirectionalEvaluationMode {
    SpecifiedDirection,
    StrongestInAzimuthCut,
    StrongestInElevationCut
};

// Where F/R looks for the strongest rear sample.
enum class FrontToRearRegion {
    // Same elevation as the front, azimuth more than 90 degrees away, as amateur modeling
    // programs read F/R. An elevation cut has no azimuth spread, so it uses the back half
    // of its own plane.
    ForwardAzimuthCut,
    // Any sample more than 90 degrees from the front in 3D, at any elevation.
    RearHemisphere3D
};

struct RadiationSample {
    double frequencyMHz{};
    double thetaDegrees{};
    double phiDegrees{};
    double verticalGainDb{};
    double horizontalGainDb{};
    double totalGainDb{};
    double axialRatio{};
    double tiltDegrees{};
    PolarizationSense polarizationSense{PolarizationSense::Unknown};
    // The RP table's place among the tables at this frequency, counted over every solve.
    int patternIndex{};
    int solve{};
};

struct RadiationMetrics {
    bool valid{};
    double peakGainDb{};
    double peakThetaDegrees{};
    double peakPhiDegrees{};
    std::vector<RadiationSample> tiedPeaks;
    std::optional<double> frontToBackDb;
};

enum class RadiationMetricAvailability {
    Missing,
    PatternNull,
    Available
};

struct RadiationFrequencyMetric {
    double frequencyMHz{};
    RadiationMetricAvailability forwardAvailability{RadiationMetricAvailability::Missing};
    RadiationMetricAvailability backAvailability{RadiationMetricAvailability::Missing};
    RadiationMetricAvailability rearAvailability{RadiationMetricAvailability::Missing};
    std::optional<double> forwardGainDb;
    std::optional<double> frontToBackDb;
    std::optional<double> frontToRearDb;
    std::optional<double> forwardThetaDegrees;
    std::optional<double> forwardPhiDegrees;
};

struct RadiationPeak {
    double frequencyMHz{};
    RadiationMetrics metrics;
    std::size_t sampleCount{};
};

struct RadiationCutPoint {
    double angleDegrees{};
    double thetaDegrees{};
    double phiDegrees{};
    double gainDb{};
};

struct RadiationCutMetrics {
    bool valid{};
    double peakAngleDegrees{};
    double peakGainDb{};
    std::vector<double> tiedPeakAnglesDegrees;
    std::optional<double> sampledBeamwidthDegrees;
    std::optional<double> interpolatedBeamwidthDegrees;
    std::optional<double> frontToBackDb;
};

struct RadiationDisplaySettings {
    double frequencyMHz{};
    RadiationComponent component{RadiationComponent::Total};
    RadiationScale scale{RadiationScale::Normalized};
    double floorDb{-40.0};

    auto operator==(const RadiationDisplaySettings&) const -> bool = default;
};

struct AnalysisResult {
    std::vector<FeedpointResult> feedpoints;
    std::vector<SegmentCurrentResult> currents;
    std::vector<RadiationSample> radiation;
    // For each solve, the model-changing cards (LD, EX, ...) the deck read since the solve
    // before it, in the order read. Empty for the first solve.
    std::vector<std::vector<std::string>> solveChanges;
    std::optional<double> averagePowerGain;
    std::optional<double> averagingSolidAnglePi;
    double referenceImpedanceOhms{50.0};
};

// Whether the result holds anything Workbench can show: feedpoints, currents or radiation.
// A solver can exit cleanly with a report that holds none of them.
[[nodiscard]] auto hasUsableResults(const AnalysisResult& result) -> bool;
[[nodiscard]] auto standingWaveRatio(std::complex<double> impedance,
    double referenceImpedance = 50.0) -> double;
[[nodiscard]] auto radiationGainDb(const RadiationSample& sample,
    RadiationComponent component) -> double;
[[nodiscard]] auto radiationMetrics(std::span<const RadiationSample> samples,
    RadiationComponent component) -> RadiationMetrics;
[[nodiscard]] auto radiationPeakAtNearestFrequency(
    std::span<const RadiationSample> samples, RadiationComponent component,
    double targetFrequencyMHz) -> std::optional<RadiationPeak>;
[[nodiscard]] auto radiationFrequencyMetrics(std::span<const RadiationSample> samples,
    RadiationComponent component, double forwardThetaDegrees, double forwardPhiDegrees,
    FrontToRearRegion rearRegion = FrontToRearRegion::ForwardAzimuthCut)
    -> std::vector<RadiationFrequencyMetric>;
[[nodiscard]] auto radiationTrackedCutFrequencyMetrics(
    std::span<const RadiationSample> samples, RadiationComponent component,
    DirectionalEvaluationMode mode, double cutAngleDegrees,
    FrontToRearRegion rearRegion = FrontToRearRegion::ForwardAzimuthCut)
    -> std::vector<RadiationFrequencyMetric>;
[[nodiscard]] auto radiationCutMetrics(std::span<const RadiationCutPoint> samples,
    bool wraps) -> RadiationCutMetrics;

}
