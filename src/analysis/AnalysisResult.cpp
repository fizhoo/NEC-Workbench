#include "analysis/AnalysisResult.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace necwb::analysis {
namespace {

constexpr auto gainTieToleranceDb = 1.0e-6;
constexpr auto directionTolerance = 1.0e-10;
constexpr auto frequencyToleranceMHz = 1.0e-6;
constexpr auto angleToleranceDegrees = 1.0e-6;

auto unitDirection(double thetaDegrees, double phiDegrees) -> std::array<double, 3>
{
    constexpr auto radiansPerDegree = std::numbers::pi / 180.0;
    const auto theta = thetaDegrees * radiansPerDegree;
    const auto phi = phiDegrees * radiansPerDegree;
    return {std::sin(theta) * std::cos(phi), std::sin(theta) * std::sin(phi), std::cos(theta)};
}

// F/B compares the front with the same elevation turned 180 degrees in azimuth, as amateur
// modeling programs do. The exact antipode would lie below the horizon for any elevated
// lobe, where an antenna over ground has no pattern.
auto frontToBackDirection(double frontThetaDegrees, double frontPhiDegrees) -> std::array<double, 3>
{
    return unitDirection(frontThetaDegrees, frontPhiDegrees + 180.0);
}

auto directionDot(const std::array<double, 3>& first, const std::array<double, 3>& second) -> double
{
    return first[0]*second[0] + first[1]*second[1] + first[2]*second[2];
}

auto normalizedDegrees(double degrees) -> double
{
    auto normalized = std::fmod(degrees, 360.0);
    if (normalized < 0.0) normalized += 360.0;
    return normalized;
}

auto directionalSample(std::span<const RadiationSample> samples, double frequencyMHz,
    const std::array<double, 3>& direction) -> const RadiationSample*
{
    const RadiationSample* selected{};
    auto bestDirectionDot = -1.0;
    for (const auto& sample : samples) {
        if (std::abs(sample.frequencyMHz - frequencyMHz) > frequencyToleranceMHz) continue;
        const auto dot = directionDot(
            unitDirection(sample.thetaDegrees, sample.phiDegrees), direction);
        if (dot > bestDirectionDot) {
            selected = &sample;
            bestDirectionDot = dot;
        }
    }
    return selected != nullptr && bestDirectionDot >= 1.0 - directionTolerance
        ? selected : nullptr;
}

struct RearSampleSearch {
    const RadiationSample* sample{};
    RadiationMetricAvailability availability{RadiationMetricAvailability::Missing};
};

auto strongestRearSample(std::span<const RadiationSample> samples, double frequencyMHz,
    double forwardThetaDegrees, double forwardPhiDegrees, RadiationComponent component)
    -> RearSampleSearch
{
    const RadiationSample* strongest{};
    auto strongestGain = -std::numeric_limits<double>::infinity();
    auto hasCoverage = false;
    for (const auto& sample : samples) {
        if (std::abs(sample.frequencyMHz - frequencyMHz) > frequencyToleranceMHz
            || std::abs(sample.thetaDegrees - forwardThetaDegrees) > angleToleranceDegrees)
            continue;
        // Rear means behind: the sides at exactly 90 degrees are not counted.
        const auto offset = normalizedDegrees(sample.phiDegrees - forwardPhiDegrees);
        if (offset <= 90.0 + angleToleranceDegrees
            || offset >= 270.0 - angleToleranceDegrees)
            continue;
        hasCoverage = true;
        const auto gain = radiationGainDb(sample, component);
        if (std::isfinite(gain) && gain > -900.0 && gain > strongestGain) {
            strongest = &sample;
            strongestGain = gain;
        }
    }
    if (strongest != nullptr)
        return {strongest, RadiationMetricAvailability::Available};
    return {nullptr, hasCoverage ? RadiationMetricAvailability::PatternNull
                                 : RadiationMetricAvailability::Missing};
}

auto strongestHemisphereSample(std::span<const RadiationSample> samples, double frequencyMHz,
    const std::array<double, 3>& frontDirection, RadiationComponent component)
    -> RearSampleSearch
{
    const RadiationSample* strongest{};
    auto strongestGain = -std::numeric_limits<double>::infinity();
    auto hasCoverage = false;
    for (const auto& sample : samples) {
        if (std::abs(sample.frequencyMHz - frequencyMHz) > frequencyToleranceMHz) continue;
        // Strictly behind: a sample exactly 90 degrees away (the zenith for a horizon
        // front) is not rear.
        if (directionDot(unitDirection(sample.thetaDegrees, sample.phiDegrees),
                frontDirection) >= -angleToleranceDegrees)
            continue;
        hasCoverage = true;
        const auto gain = radiationGainDb(sample, component);
        if (std::isfinite(gain) && gain > -900.0 && gain > strongestGain) {
            strongest = &sample;
            strongestGain = gain;
        }
    }
    if (strongest != nullptr)
        return {strongest, RadiationMetricAvailability::Available};
    return {nullptr, hasCoverage ? RadiationMetricAvailability::PatternNull
                                 : RadiationMetricAvailability::Missing};
}

auto interpolatedCrossing(double outsideAngle, double outsideGain,
    double insideAngle, double insideGain, double threshold) -> double
{
    const auto gainDifference = insideGain - outsideGain;
    if (std::abs(gainDifference) <= std::numeric_limits<double>::epsilon()) return outsideAngle;
    return outsideAngle + (threshold - outsideGain)
        * (insideAngle - outsideAngle) / gainDifference;
}

}

auto hasUsableResults(const AnalysisResult& result) -> bool
{
    return !result.feedpoints.empty() || !result.currents.empty() || !result.radiation.empty();
}

auto standingWaveRatio(std::complex<double> impedance, double referenceImpedance) -> double
{
    if (referenceImpedance <= 0.0) {
        return std::numeric_limits<double>::infinity();
    }
    const auto denominator = impedance + referenceImpedance;
    if (std::abs(denominator) == 0.0) {
        return std::numeric_limits<double>::infinity();
    }
    const auto reflectionMagnitude = std::abs((impedance - referenceImpedance) / denominator);
    if (reflectionMagnitude >= 1.0) {
        return std::numeric_limits<double>::infinity();
    }
    return (1.0 + reflectionMagnitude) / (1.0 - reflectionMagnitude);
}

auto radiationGainDb(const RadiationSample& sample, RadiationComponent component) -> double
{
    if (component == RadiationComponent::Total) return sample.totalGainDb;
    if (component == RadiationComponent::Vertical) return sample.verticalGainDb;
    if (component == RadiationComponent::Horizontal) return sample.horizontalGainDb;
    if (!std::isfinite(sample.totalGainDb) || sample.totalGainDb <= -900.0)
        return sample.totalGainDb;

    const auto ratio = std::clamp(sample.axialRatio, 0.0, 1.0);
    const auto denominator = 2.0 * (1.0 + ratio*ratio);
    const auto dominantFraction = (1.0 + ratio)*(1.0 + ratio) / denominator;
    const auto oppositeFraction = (1.0 - ratio)*(1.0 - ratio) / denominator;
    const auto wantsRight = component == RadiationComponent::RightHandCircular;
    auto fraction = 0.5;
    if (sample.polarizationSense == PolarizationSense::RightHand)
        fraction = wantsRight ? dominantFraction : oppositeFraction;
    else if (sample.polarizationSense == PolarizationSense::LeftHand)
        fraction = wantsRight ? oppositeFraction : dominantFraction;
    return fraction <= 0.0 ? -999.99 : sample.totalGainDb + 10.0*std::log10(fraction);
}

auto radiationMetrics(std::span<const RadiationSample> samples,
    RadiationComponent component) -> RadiationMetrics
{
    RadiationMetrics result;
    const RadiationSample* peak{};
    auto peakGain = -std::numeric_limits<double>::infinity();
    for (const auto& sample : samples) {
        const auto gain = radiationGainDb(sample, component);
        if (std::isfinite(gain) && gain > -900.0 && gain > peakGain) {
            peak = &sample;
            peakGain = gain;
        }
    }
    if (peak == nullptr) return result;

    result.valid = true;
    result.peakGainDb = peakGain;
    result.peakThetaDegrees = peak->thetaDegrees;
    result.peakPhiDegrees = peak->phiDegrees;
    for (const auto& sample : samples) {
        const auto gain = radiationGainDb(sample, component);
        if (!std::isfinite(gain) || gain <= -900.0
            || std::abs(gain - peakGain) > gainTieToleranceDb) continue;
        const auto direction = unitDirection(sample.thetaDegrees, sample.phiDegrees);
        if (std::ranges::none_of(result.tiedPeaks, [direction](const auto& tiedPeak) {
                return directionDot(direction,
                    unitDirection(tiedPeak.thetaDegrees, tiedPeak.phiDegrees))
                    >= 1.0 - directionTolerance;
            })) {
            result.tiedPeaks.push_back(sample);
        }
    }
    const auto backDirection = frontToBackDirection(peak->thetaDegrees, peak->phiDegrees);
    const RadiationSample* back{};
    auto bestDirectionDot = -1.0;
    for (const auto& sample : samples) {
        const auto gain = radiationGainDb(sample, component);
        if (!std::isfinite(gain) || gain <= -900.0) continue;
        const auto dot = directionDot(unitDirection(sample.thetaDegrees, sample.phiDegrees), backDirection);
        if (dot > bestDirectionDot) {
            bestDirectionDot = dot;
            back = &sample;
        }
    }
    if (back != nullptr && bestDirectionDot >= 1.0 - directionTolerance)
        result.frontToBackDb = peakGain - radiationGainDb(*back, component);
    return result;
}

auto radiationPeakAtNearestFrequency(std::span<const RadiationSample> samples,
    RadiationComponent component, double targetFrequencyMHz)
    -> std::optional<RadiationPeak>
{
    std::vector<double> frequencies;
    frequencies.reserve(samples.size());
    for (const auto& sample : samples) {
        if (std::isfinite(sample.frequencyMHz)
            && std::ranges::none_of(frequencies, [frequency = sample.frequencyMHz](double value) {
                return std::abs(value - frequency) <= frequencyToleranceMHz;
            })) {
            frequencies.push_back(sample.frequencyMHz);
        }
    }
    if (frequencies.empty()) return std::nullopt;

    const auto nearest = std::ranges::min_element(frequencies,
        [targetFrequencyMHz](double left, double right) {
            return std::abs(left - targetFrequencyMHz)
                < std::abs(right - targetFrequencyMHz);
        });
    std::vector<RadiationSample> selected;
    for (const auto& sample : samples) {
        if (std::abs(sample.frequencyMHz - *nearest) <= frequencyToleranceMHz)
            selected.push_back(sample);
    }
    auto metrics = radiationMetrics(selected, component);
    if (!metrics.valid) return std::nullopt;
    return RadiationPeak{*nearest, std::move(metrics), selected.size()};
}

auto radiationFrequencyMetrics(std::span<const RadiationSample> samples,
    RadiationComponent component, double forwardThetaDegrees, double forwardPhiDegrees,
    FrontToRearRegion rearRegion) -> std::vector<RadiationFrequencyMetric>
{
    std::vector<double> frequencies;
    for (const auto& sample : samples) frequencies.push_back(sample.frequencyMHz);
    std::ranges::sort(frequencies);
    const auto duplicates = std::ranges::unique(frequencies, [](double left, double right) {
        return std::abs(left - right) <= frequencyToleranceMHz;
    });
    frequencies.erase(duplicates.begin(), duplicates.end());

    const auto frontDirection = unitDirection(forwardThetaDegrees, forwardPhiDegrees);
    const auto backDirection = frontToBackDirection(forwardThetaDegrees, forwardPhiDegrees);
    std::vector<RadiationFrequencyMetric> result;
    result.reserve(frequencies.size());
    for (const auto frequencyMHz : frequencies) {
        RadiationFrequencyMetric metric;
        metric.frequencyMHz = frequencyMHz;
        const auto* front = directionalSample(samples, frequencyMHz, frontDirection);
        if (front != nullptr) {
            const auto frontGain = radiationGainDb(*front, component);
            if (std::isfinite(frontGain) && frontGain > -900.0) {
                metric.forwardAvailability = RadiationMetricAvailability::Available;
                metric.forwardGainDb = frontGain;
                metric.forwardThetaDegrees = front->thetaDegrees;
                metric.forwardPhiDegrees = front->phiDegrees;
                if (const auto* back = directionalSample(samples, frequencyMHz, backDirection)) {
                    const auto backGain = radiationGainDb(*back, component);
                    if (std::isfinite(backGain) && backGain > -900.0) {
                        metric.backAvailability = RadiationMetricAvailability::Available;
                        metric.frontToBackDb = frontGain - backGain;
                    } else {
                        metric.backAvailability = RadiationMetricAvailability::PatternNull;
                    }
                }
                const auto rear = rearRegion == FrontToRearRegion::RearHemisphere3D
                    ? strongestHemisphereSample(samples, frequencyMHz, frontDirection, component)
                    : strongestRearSample(samples, frequencyMHz,
                          forwardThetaDegrees, forwardPhiDegrees, component);
                metric.rearAvailability = rear.availability;
                if (rear.sample != nullptr) {
                    const auto rearGain = radiationGainDb(*rear.sample, component);
                    if (std::isfinite(rearGain) && rearGain > -900.0)
                        metric.frontToRearDb = frontGain - rearGain;
                }
            } else {
                metric.forwardAvailability = RadiationMetricAvailability::PatternNull;
            }
        }
        result.push_back(metric);
    }
    return result;
}

auto radiationTrackedCutFrequencyMetrics(std::span<const RadiationSample> samples,
    RadiationComponent component, DirectionalEvaluationMode mode,
    double cutAngleDegrees, FrontToRearRegion rearRegion) -> std::vector<RadiationFrequencyMetric>
{
    std::vector<double> frequencies;
    for (const auto& sample : samples) frequencies.push_back(sample.frequencyMHz);
    std::ranges::sort(frequencies);
    const auto duplicates = std::ranges::unique(frequencies, [](double left, double right) {
        return std::abs(left - right) <= frequencyToleranceMHz;
    });
    frequencies.erase(duplicates.begin(), duplicates.end());

    std::vector<RadiationFrequencyMetric> result;
    result.reserve(frequencies.size());
    for (const auto frequencyMHz : frequencies) {
        RadiationFrequencyMetric metric;
        metric.frequencyMHz = frequencyMHz;
        const RadiationSample* front{};
        auto strongestGain = -std::numeric_limits<double>::infinity();
        auto hasFrontCoverage = false;
        for (const auto& sample : samples) {
            if (std::abs(sample.frequencyMHz - frequencyMHz) > frequencyToleranceMHz)
                continue;
            // An elevation cut is the vertical plane at phi = cut angle; negative theta and
            // phi + 180 describe the same plane, so test the direction rather than the angles.
            constexpr auto radiansPerDegree = std::numbers::pi / 180.0;
            const auto inPrimaryCut = mode == DirectionalEvaluationMode::StrongestInElevationCut
                ? std::abs(std::sin(sample.thetaDegrees * radiansPerDegree)
                      * std::sin((sample.phiDegrees - cutAngleDegrees) * radiansPerDegree))
                    <= 1.0e-6
                : std::abs(sample.thetaDegrees - cutAngleDegrees) <= angleToleranceDegrees;
            if (!inPrimaryCut) continue;
            hasFrontCoverage = true;
            const auto gain = radiationGainDb(sample, component);
            if (std::isfinite(gain) && gain > -900.0 && gain > strongestGain) {
                front = &sample;
                strongestGain = gain;
            }
        }
        if (front == nullptr) {
            metric.forwardAvailability = hasFrontCoverage
                ? RadiationMetricAvailability::PatternNull
                : RadiationMetricAvailability::Missing;
            result.push_back(metric);
            continue;
        }

        metric.forwardAvailability = RadiationMetricAvailability::Available;
        metric.forwardGainDb = strongestGain;
        metric.forwardThetaDegrees = front->thetaDegrees;
        metric.forwardPhiDegrees = front->phiDegrees;
        const auto frontDirection = unitDirection(front->thetaDegrees, front->phiDegrees);
        // Both tracked cuts contain the back direction: an elevation cut's negative-theta half
        // is the opposite azimuth.
        const auto backDirection = frontToBackDirection(front->thetaDegrees, front->phiDegrees);
        if (const auto* back = directionalSample(samples, frequencyMHz, backDirection)) {
            const auto backGain = radiationGainDb(*back, component);
            if (std::isfinite(backGain) && backGain > -900.0) {
                metric.backAvailability = RadiationMetricAvailability::Available;
                metric.frontToBackDb = strongestGain - backGain;
            } else {
                metric.backAvailability = RadiationMetricAvailability::PatternNull;
            }
        }

        // An azimuth cut reads F/R around the compass at the lobe's elevation; the 3D rule
        // shrinks that rear half on an elevated cut and leaves nothing above 45 degrees.
        const auto rear = mode == DirectionalEvaluationMode::StrongestInAzimuthCut
                && rearRegion == FrontToRearRegion::ForwardAzimuthCut
            ? strongestRearSample(samples, frequencyMHz, front->thetaDegrees,
                  front->phiDegrees, component)
            : strongestHemisphereSample(samples, frequencyMHz, frontDirection, component);
        metric.rearAvailability = rear.availability;
        if (rear.sample != nullptr)
            metric.frontToRearDb = strongestGain - radiationGainDb(*rear.sample, component);
        result.push_back(metric);
    }
    return result;
}

auto radiationCutMetrics(std::span<const RadiationCutPoint> samples, bool wraps)
    -> RadiationCutMetrics
{
    RadiationCutMetrics result;
    std::vector<RadiationCutPoint> values;
    for (const auto& sample : samples) {
        if (std::isfinite(sample.gainDb) && sample.gainDb > -900.0) values.push_back(sample);
    }
    if (values.empty()) return result;
    std::ranges::sort(values, {}, &RadiationCutPoint::angleDegrees);
    const auto peak = std::ranges::max_element(values, {}, &RadiationCutPoint::gainDb);
    const auto peakIndex = static_cast<std::size_t>(std::distance(values.begin(), peak));
    result.valid = true;
    result.peakAngleDegrees = peak->angleDegrees;
    result.peakGainDb = peak->gainDb;
    std::vector<std::array<double, 3>> tiedDirections;
    for (const auto& sample : values) {
        if (std::abs(sample.gainDb - peak->gainDb) <= gainTieToleranceDb) {
            const auto direction = unitDirection(sample.thetaDegrees, sample.phiDegrees);
            if (std::ranges::any_of(tiedDirections, [direction](const auto& existing) {
                    return directionDot(direction, existing) >= 1.0 - directionTolerance;
                })) continue;
            result.tiedPeakAnglesDegrees.push_back(sample.angleDegrees);
            tiedDirections.push_back(direction);
        }
    }

    const auto backDirection = frontToBackDirection(peak->thetaDegrees, peak->phiDegrees);
    const RadiationCutPoint* back{};
    auto bestDirectionDot = -1.0;
    for (const auto& sample : values) {
        const auto dot = directionDot(unitDirection(sample.thetaDegrees, sample.phiDegrees), backDirection);
        if (dot > bestDirectionDot) {
            bestDirectionDot = dot;
            back = &sample;
        }
    }
    if (back != nullptr && bestDirectionDot >= 1.0 - directionTolerance)
        result.frontToBackDb = peak->gainDb - back->gainDb;

    const auto threshold = peak->gainDb - 3.0;
    auto leftInsideAngle = peak->angleDegrees;
    auto rightInsideAngle = peak->angleDegrees;
    std::optional<double> leftCrossing;
    std::optional<double> rightCrossing;
    for (auto step = std::size_t{1}; step < values.size(); ++step) {
        if (!wraps && step > peakIndex) break;
        const auto index = (peakIndex + values.size() - step) % values.size();
        auto angle = values[index].angleDegrees;
        if (index >= peakIndex) angle -= 360.0;
        if (values[index].gainDb <= threshold) {
            leftCrossing = interpolatedCrossing(angle, values[index].gainDb,
                leftInsideAngle, values[(index + 1) % values.size()].gainDb, threshold);
            break;
        }
        leftInsideAngle = angle;
    }
    for (auto step = std::size_t{1}; step < values.size(); ++step) {
        if (!wraps && peakIndex + step >= values.size()) break;
        const auto index = (peakIndex + step) % values.size();
        auto angle = values[index].angleDegrees;
        if (index <= peakIndex) angle += 360.0;
        if (values[index].gainDb <= threshold) {
            const auto insideIndex = (index + values.size() - 1) % values.size();
            rightCrossing = interpolatedCrossing(angle, values[index].gainDb,
                rightInsideAngle, values[insideIndex].gainDb, threshold);
            break;
        }
        rightInsideAngle = angle;
    }
    if (leftCrossing && rightCrossing) {
        result.sampledBeamwidthDegrees = rightInsideAngle - leftInsideAngle;
        result.interpolatedBeamwidthDegrees = *rightCrossing - *leftCrossing;
    } else if (wraps && values.size() > 1
        && std::ranges::all_of(values, [threshold](const auto& sample) {
            return sample.gainDb > threshold;
        })) {
        result.sampledBeamwidthDegrees = 360.0;
        result.interpolatedBeamwidthDegrees = 360.0;
    }
    return result;
}

}
