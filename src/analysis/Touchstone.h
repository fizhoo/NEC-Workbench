#pragma once

#include <complex>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace necwb::analysis {

// A one-port Touchstone (.s1p) file, as a VNA or antenna analyzer saves it: an option line
// "# <Hz|kHz|MHz|GHz> S <RI|MA|DB> R <ohms>" (any order, each part optional: GHz, MA and
// 50 Ω by default), "!" comments, and one "frequency value value" line per point.

struct MeasuredReflection {
    double frequencyMHz{};
    // S11 against the file's reference impedance.
    std::complex<double> reflection;
};

struct TouchstoneFile {
    double referenceImpedanceOhms{50.0};
    // The option line's frequency unit ("Hz", "kHz", "MHz", "GHz") and value format ("MA",
    // "DB", "RI"), as the file gave them or by default, for telling the user what was read.
    std::string frequencyUnit{"GHz"};
    std::string format{"MA"};
    // In ascending frequency, as the format requires.
    std::vector<MeasuredReflection> points;
};

struct TouchstoneParse {
    std::optional<TouchstoneFile> file;
    // Why the file was refused, with its line number where there is one.
    std::string error;
};

// Refuses Y, Z, H and G parameter files, Touchstone 2 files and any line it cannot read.
[[nodiscard]] auto parseTouchstoneS1p(std::string_view text) -> TouchstoneParse;

struct MeasuredImpedance {
    double frequencyMHz{};
    std::complex<double> impedance;
    // One or more samples just before this one were dropped: a trace breaks here rather than
    // joining across them.
    bool gapBefore{};
};

// Each point's impedance, from S11 and the file's reference, so it can be drawn against any
// Z0. A point whose impedance is not finite (Γ = 1 exactly, an ideal open, or one that
// overflows) is left out, counted in dropped, its frequency added to droppedMHz (ascending),
// and the next point kept is marked gapBefore.
[[nodiscard]] auto measuredImpedances(const TouchstoneFile& file, int* dropped = nullptr,
    std::vector<double>* droppedMHz = nullptr) -> std::vector<MeasuredImpedance>;

// The sample a readout at one frequency may show, from samples in ascending frequency.
struct MeasuredSampleNear {
    // The nearest sample; nothing when there are none.
    std::optional<std::size_t> index{};
    // The frequency asked for less the nearest sample's (At: − sample), in MHz.
    double deltaMHz{};
    // Whether the sample stands for that frequency: it lies within the range of the samples
    // and no farther from the sample than half the sample spacing there, the smaller of the
    // gaps to the sample's neighbours in the file. Those neighbours include the holes: samples
    // of the file that are not among these (dropped, or not shown), so a frequency nearer a
    // hole than any sample has no measurement. In an even sweep with no holes that holds
    // everywhere in range; across a sparse stretch its middle is not covered. A file of one
    // sample covers only its own frequency.
    bool covered{};
};
// holesMHz: the frequencies of the file's samples that are not among these, ascending.
[[nodiscard]] auto measuredSampleNear(std::size_t count,
    const std::function<double(std::size_t)>& frequencyMHz, double atMHz,
    const std::vector<double>& holesMHz = {}) -> MeasuredSampleNear;

}
