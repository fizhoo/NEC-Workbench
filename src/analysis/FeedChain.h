#pragma once

#include "analysis/AnalysisResult.h"
#include "analysis/TwoPort.h"
#include "model/FeedChain.h"

#include <complex>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace necwb::analysis {

// Where an impedance is read: at the antenna's feedpoint, or at the radio end of the feed chain.
enum class ReferencePlane { Feedpoint, Radio };

// One step of the chain's electrical sequence: a part (by its index in FeedChain::match), or a
// slice of the main line between two places along it, in meters from the antenna.
struct ChainStep {
    enum class Kind { Part, Slice };
    Kind kind{Kind::Part};
    std::size_t index{};
    double fromMeters{};
    double toMeters{};

    auto operator==(const ChainStep&) const -> bool = default;
};

// The chain from the feedpoint toward the radio: the feedpoint parts, the main line cut into
// slices at each part along it (each worked out at its effectiveDistance), then the radio
// parts, all in electricalOrder. A slice of no length is left out, but a line always gives at
// least one slice. Every result that goes through the chain walks this sequence.
[[nodiscard]] auto electricalSequence(const model::FeedChain& chain) -> std::vector<ChainStep>;
// One row of the Feed page's physical list, from the antenna to the radio: the antenna end, a
// part or a slice of the main line as electricalSequence gives them, and the radio end.
struct NetworkRow {
    enum class Kind { Antenna, Part, Slice, Radio };
    Kind kind{Kind::Antenna};
    // A part's index in FeedChain::match.
    std::size_t index{};
    // A slice's ends, in meters from the antenna.
    double fromMeters{};
    double toMeters{};
    // A part's label (model::partLabels) and its warning (model::partWarnings), if any.
    std::string label;
    std::string warning;
};
// The warnings' lengths as written, or all in feet or all in meters (model::partWarnings).
[[nodiscard]] auto networkRows(const model::FeedChain& chain,
    std::optional<bool> inFeet = std::nullopt) -> std::vector<NetworkRow>;
// One step at a frequency as a two-port, its effect scaled by fraction as matchElementTwoPort
// does (a slice by its length, the balun's ratio as ratio^fraction and its loss by fraction).
[[nodiscard]] auto chainStepTwoPort(const model::FeedChain& chain, const ChainStep& step,
    double frequencyMHz, double referenceImpedanceOhms, double fraction = 1.0)
    -> std::optional<TwoPort>;
// The impedance the balun's loss is matched to: the main line's nominal Z0 for a balun at the
// feedpoint end or along the line, else (at the radio end, or with no line) the reference.
[[nodiscard]] auto balunPadImpedance(const model::FeedChain& chain,
    const model::MatchElement& balun, double referenceImpedanceOhms) -> double;

// The impedance traced by each part in turn at one frequency, from the feedpoint impedance to
// the radio's: each part's path starts where the one before ended. It stops at a part that
// cannot be worked out.
struct ChainPathSegment {
    ChainStep step;
    std::vector<std::complex<double>> impedances;
};
[[nodiscard]] auto chainPath(const model::FeedChain& chain, double frequencyMHz,
    double referenceImpedanceOhms, std::complex<double> feedpointImpedance, int samples = 32)
    -> std::vector<ChainPathSegment>;

// The chain at one frequency, radio at port 1 and feedpoint at port 2; nothing for a part
// that cannot be worked out, such as a line of unknown type. The reference impedance (the
// chart's Z0) is what a balun's loss is matched to at the radio end or with no line.
[[nodiscard]] auto feedChainTwoPort(const model::FeedChain& chain, double frequencyMHz,
    double referenceImpedanceOhms) -> std::optional<TwoPort>;
// An impedance read at one plane, as seen at another: forward through the chain toward the
// radio, or back from the radio to the feedpoint (de-embedding). The same plane returns it.
[[nodiscard]] auto impedanceAtPlane(const model::FeedChain& chain, double frequencyMHz,
    double referenceImpedanceOhms, std::complex<double> impedance, ReferencePlane from,
    ReferencePlane to) -> std::optional<std::complex<double>>;
// Power from the radio over power into the feedpoint, in dB, with this feedpoint impedance:
// the chain's matched loss plus what the mismatch adds.
[[nodiscard]] auto feedChainLossDb(const model::FeedChain& chain, double frequencyMHz,
    double referenceImpedanceOhms, std::complex<double> feedpointImpedance)
    -> std::optional<double>;
// The source among these feedpoints that the chain feeds: the one it names, else the lowest
// tag and segment. Nothing without feedpoints.
[[nodiscard]] auto fedSource(const model::FeedChain& chain,
    std::span<const FeedpointResult> feedpoints) -> std::optional<std::pair<int, int>>;

// What the result views need to show impedances at one plane: the chain, the plane shown, and
// where a measured file was measured. Without a chain both planes are the feedpoint, so every
// impedance is shown as it is.
struct FeedPlanes {
    std::optional<model::FeedChain> chain;
    ReferencePlane shown{ReferencePlane::Feedpoint};
    ReferencePlane measuredAt{ReferencePlane::Feedpoint};

    auto operator==(const FeedPlanes&) const -> bool = default;
    // A balun, a line or a matching part is set.
    [[nodiscard]] auto hasChain() const -> bool { return chain && !chain->empty(); }
    // The radio plane is shown: only the source the chain feeds is.
    [[nodiscard]] auto atRadio() const -> bool
    {
        return hasChain() && shown == ReferencePlane::Radio;
    }
    // A feedpoint impedance at the plane shown.
    [[nodiscard]] auto model(double frequencyMHz, double referenceImpedanceOhms,
        std::complex<double> impedance) const -> std::optional<std::complex<double>>;
    // A measured impedance, moved from where it was measured to the plane shown.
    [[nodiscard]] auto measured(double frequencyMHz, double referenceImpedanceOhms,
        std::complex<double> impedance) const -> std::optional<std::complex<double>>;
};

}
