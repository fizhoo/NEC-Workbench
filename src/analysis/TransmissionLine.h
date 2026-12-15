#pragma once

#include "analysis/TwoPort.h"
#include "model/FeedChain.h"

#include <complex>
#include <optional>

namespace necwb::analysis {

// A uniform line from its datasheet figures. Its matched loss in dB/100 ft is
// sqrtCoefficient·√f + linearCoefficient·f (f in MHz): the √f term is conductor loss, which
// sets the series resistance, and the f term dielectric loss, which sets the shunt
// conductance. With the nominal Z0 and velocity factor these give R, L, G and C per meter,
// and from them the complex characteristic impedance and propagation constant.
struct LineSpec {
    double characteristicImpedanceOhms{50.0};
    double velocityFactor{1.0};
    double sqrtCoefficient{};
    double linearCoefficient{};
};

// The loss terms through one or two matched-loss points. One point puts all the loss in √f; two
// split it, a term that would come out negative being dropped and the rest fitted to the first.
[[nodiscard]] auto lineSpec(double characteristicImpedanceOhms, double velocityFactor,
    model::LineLossPoint loss, std::optional<model::LineLossPoint> secondLoss = std::nullopt)
    -> LineSpec;
// A preset's or a custom line's figures; nothing for an unknown preset name.
[[nodiscard]] auto lineSpec(const model::FeedLine& line) -> std::optional<LineSpec>;

[[nodiscard]] auto matchedLossDbPer100Feet(const LineSpec& line, double frequencyMHz) -> double;
// The complex characteristic impedance at a frequency.
[[nodiscard]] auto characteristicImpedance(const LineSpec& line, double frequencyMHz)
    -> std::complex<double>;
// A length of line at a frequency as a two-port.
[[nodiscard]] auto lineTwoPort(const LineSpec& line, double lengthMeters, double frequencyMHz)
    -> TwoPort;

}
