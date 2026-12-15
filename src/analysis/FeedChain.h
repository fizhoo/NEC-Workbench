#pragma once

#include "analysis/AnalysisResult.h"
#include "analysis/TwoPort.h"
#include "model/FeedChain.h"

#include <complex>
#include <optional>
#include <span>
#include <utility>

namespace necwb::analysis {

// Where an impedance is read: at the antenna's feedpoint, or at the radio end of the feed chain.
enum class ReferencePlane { Feedpoint, Radio };

// The chain at one frequency, radio at port 1 and feedpoint at port 2; nothing for a line of
// unknown type. The reference impedance (the chart's Z0) is what a balun's loss is matched to
// when no line follows it on its radio side.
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
    // A balun or a line is set.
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
