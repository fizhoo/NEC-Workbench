#include "analysis/TransmissionLine.h"

#include <cmath>
#include <numbers>

namespace necwb::analysis {
namespace {

constexpr auto SpeedOfLight = 299'792'458.0;
constexpr auto MetersPer100Feet = 30.48;

auto nepersPerMeter(double dbPer100Feet) -> double
{
    return dbPer100Feet * std::numbers::ln10 / 20.0 / MetersPer100Feet;
}

struct Constants {
    std::complex<double> impedance;
    std::complex<double> propagation;
};

auto constants(const LineSpec& line, double frequencyMHz) -> Constants
{
    const auto omega = 2.0 * std::numbers::pi * frequencyMHz * 1.0e6;
    const auto z0 = line.characteristicImpedanceOhms;
    const auto speed = line.velocityFactor * SpeedOfLight;
    const auto conductor = nepersPerMeter(line.sqrtCoefficient * std::sqrt(frequencyMHz));
    const auto dielectric = nepersPerMeter(line.linearCoefficient * frequencyMHz);
    const std::complex<double> series{2.0 * z0 * conductor, omega * z0 / speed};
    const std::complex<double> shunt{2.0 * dielectric / z0, omega / (z0 * speed)};
    return {std::sqrt(series / shunt), std::sqrt(series * shunt)};
}

}

auto lineSpec(double characteristicImpedanceOhms, double velocityFactor,
    model::LineLossPoint loss, std::optional<model::LineLossPoint> secondLoss) -> LineSpec
{
    LineSpec spec{characteristicImpedanceOhms, velocityFactor, 0.0, 0.0};
    const auto allRoot = [&spec](const model::LineLossPoint& point) {
        spec.sqrtCoefficient = point.dbPer100Feet / std::sqrt(point.frequencyMHz);
        spec.linearCoefficient = 0.0;
    };
    if (!secondLoss || secondLoss->frequencyMHz == loss.frequencyMHz) {
        allRoot(loss);
        return spec;
    }
    // k1 √f1 + k2 f1 = a1 and k1 √f2 + k2 f2 = a2.
    const auto r1 = std::sqrt(loss.frequencyMHz);
    const auto r2 = std::sqrt(secondLoss->frequencyMHz);
    const auto determinant = r1 * secondLoss->frequencyMHz - r2 * loss.frequencyMHz;
    const auto root = (loss.dbPer100Feet * secondLoss->frequencyMHz
        - secondLoss->dbPer100Feet * loss.frequencyMHz) / determinant;
    const auto linear = (r1 * secondLoss->dbPer100Feet - r2 * loss.dbPer100Feet) / determinant;
    if (linear < 0.0) {
        allRoot(loss);
    } else if (root < 0.0) {
        spec.linearCoefficient = loss.dbPer100Feet / loss.frequencyMHz;
    } else {
        spec.sqrtCoefficient = root;
        spec.linearCoefficient = linear;
    }
    return spec;
}

auto lineSpec(const model::FeedLine& line) -> std::optional<LineSpec>
{
    if (line.type == model::CustomLineType) {
        return lineSpec(line.characteristicImpedanceOhms, line.velocityFactor, line.loss,
            line.secondLoss);
    }
    const auto* preset = model::findFeedLinePreset(line.type);
    if (preset == nullptr) return std::nullopt;
    return lineSpec(preset->characteristicImpedanceOhms, preset->velocityFactor, preset->loss,
        preset->secondLoss);
}

auto matchedLossDbPer100Feet(const LineSpec& line, double frequencyMHz) -> double
{
    return line.sqrtCoefficient * std::sqrt(frequencyMHz) + line.linearCoefficient * frequencyMHz;
}

auto characteristicImpedance(const LineSpec& line, double frequencyMHz) -> std::complex<double>
{
    return constants(line, frequencyMHz).impedance;
}

auto lineTwoPort(const LineSpec& line, double lengthMeters, double frequencyMHz) -> TwoPort
{
    const auto [impedance, propagation] = constants(line, frequencyMHz);
    const auto cosh = std::cosh(propagation * lengthMeters);
    const auto sinh = std::sinh(propagation * lengthMeters);
    return {cosh, impedance * sinh, sinh / impedance, cosh};
}

}
