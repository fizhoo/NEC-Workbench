#pragma once

#include <complex>
#include <optional>

namespace necwb::analysis {

// A linear two-port as its ABCD (chain) matrix: V1 = A V2 + B I2, I1 = C V2 + D I2, with I2
// flowing out of port 2 into its load. Port 1 faces the radio, port 2 the antenna.
struct TwoPort {
    std::complex<double> a{1.0};
    std::complex<double> b{};
    std::complex<double> c{};
    std::complex<double> d{1.0};
};

// The first two-port, then the second behind it (further from port 1).
[[nodiscard]] auto cascade(const TwoPort& first, const TwoPort& second) -> TwoPort;
// The impedance seen at port 1 with a load on port 2; nothing where it has no finite value.
[[nodiscard]] auto inputImpedance(const TwoPort& network, std::complex<double> load)
    -> std::optional<std::complex<double>>;
// The load on port 2 that gives this impedance at port 1: the inverse of inputImpedance.
// Nothing for a network that gives the same input for every load, such as a shunt short.
[[nodiscard]] auto loadImpedance(const TwoPort& network, std::complex<double> input)
    -> std::optional<std::complex<double>>;
// Power into port 1 over power into the load, in dB; nothing for a load that takes no power.
[[nodiscard]] auto powerLossDb(const TwoPort& network, std::complex<double> load)
    -> std::optional<double>;

// An ideal transformer of impedance ratio port 2 : port 1 (4 for a 4:1 balun).
[[nodiscard]] auto idealTransformer(double impedanceRatio) -> TwoPort;
// A matched attenuator of this loss for a system of this impedance.
[[nodiscard]] auto matchedPad(double lossDb, double impedanceOhms) -> TwoPort;

}
