#pragma once

#include <complex>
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
};

// Each point's impedance, from S11 and the file's reference, so it can be drawn against any
// Z0. A point at Γ = 1 exactly, an ideal open, has no finite impedance and is left out.
[[nodiscard]] auto measuredImpedances(const TouchstoneFile& file) -> std::vector<MeasuredImpedance>;

}
