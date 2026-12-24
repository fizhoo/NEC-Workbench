#pragma once

#include "analysis/TwoPort.h"
#include "model/FeedChain.h"

#include "analysis/TransmissionLine.h"

#include <complex>
#include <cstdint>
#include <optional>
#include <vector>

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

// Dragging a part along the main line on the Smith chart (docs/design/feed-chain-order.md §7).
// The impedance just before the part (on its antenna side) as it moves between its limits
// (model::positionLimits): worked out through the chain's real, lossy steps up to the lower
// limit, then along the main line, which is all there is between the limits. Γ is at the
// chart's reference impedance, sampled at 64 points or more per half wavelength.
struct PositionTrack {
    double fromMeters{};
    double toMeters{};
    // Half a wavelength on the main line at this frequency.
    double halfWaveMeters{};
    std::vector<double> distances;
    std::vector<std::complex<double>> reflections;
    // What the track continues from, to work it out past its limits.
    LineSpec line;
    double frequencyMHz{};
    double referenceImpedanceOhms{50.0};
    std::complex<double> startImpedance;
};
// Nothing for a part that cannot be dragged along the line, or a chain that cannot be worked
// out up to it.
[[nodiscard]] auto positionTrack(const model::FeedChain& chain, std::uint64_t id,
    double frequencyMHz, double referenceImpedanceOhms, std::complex<double> feedpointImpedance)
    -> std::optional<PositionTrack>;
// Γ just before the part with it at this distance, also past the track's limits.
[[nodiscard]] auto trackReflection(const PositionTrack& track, double meters)
    -> std::optional<std::complex<double>>;
// The distance whose point on the track is nearest the pointer's Γ, searched only within a
// quarter wavelength each way of the current distance, so it follows the line's phase and never
// jumps by half a wavelength to another turn of the spiral. The search carries the line on past
// the limits, and the result is then held within them: a pointer past a limit stops the part
// there.
[[nodiscard]] auto projectPosition(const PositionTrack& track, double currentMeters,
    std::complex<double> pointer) -> double;
// How far Γ moves, at most, over half a wavelength from this distance: on a matched line next
// to nothing, so dragging along it cannot be seen.
[[nodiscard]] auto positionSpan(const PositionTrack& track, double atMeters) -> double;

}
