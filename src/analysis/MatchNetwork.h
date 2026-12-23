#pragma once

#include "analysis/TwoPort.h"
#include "model/FeedChain.h"

#include <complex>
#include <optional>

namespace necwb::analysis {

// The parts of a matching network as two-ports, and the inverse used to drag one on the Smith
// chart. Port 1 faces the radio, port 2 the antenna, as for the rest of the feed chain.

// A part at a frequency, its effect scaled by fraction (0 none, 1 all) so its path can be
// drawn: a series part's impedance and a shunt part's admittance scale, a line's length, a
// transformer's ratio as ratio^fraction. Nothing for a value it cannot have (a part of zero
// or negative value, a Q of zero or less, a line of unknown type or negative length). A stub
// is defined at every length: an open one of length 0 adds nothing, and a shorted one of length
// 0 (or any stub that is a short at this frequency) shorts the line, so the radio side sees 0 Ω.
// Nothing for the balun, whose loss depends on the chain (chainStepTwoPort).
[[nodiscard]] auto matchElementTwoPort(const model::MatchElement& element, double frequencyMHz,
    double fraction = 1.0) -> std::optional<TwoPort>;

// The part with its value changed so that, with "before" on its antenna side, the radio side
// sees as near "target" as the part can reach: a series reactance or resistance takes the
// difference in X or R, a shunt one in B or G, a transformer the ratio of magnitudes, a line
// or stub the length (the one nearest its present length, as lengths repeat every half
// wavelength). Losses and Q are left out of the inverse. Nothing where the part cannot move
// that way: an inductor asked for a capacitive change, a resistor for a negative one, or the
// balun.
[[nodiscard]] auto elementForImpedance(const model::MatchElement& element, double frequencyMHz,
    std::complex<double> before, std::complex<double> target) -> std::optional<model::MatchElement>;

}
