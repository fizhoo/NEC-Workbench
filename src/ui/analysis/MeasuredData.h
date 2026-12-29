#pragma once

#include "analysis/FeedChain.h"
#include "analysis/Touchstone.h"
#include "nec/FeedChainComment.h"

#include <QColor>
#include <QString>
#include <QStringList>

#include <memory>
#include <optional>
#include <vector>

namespace necwb::ui {

// A measured .s1p file shown over the model's results: on the Smith chart in full, and as R, X
// and SWR on the sweep plots within the model's frequencies. With a feed chain set it is moved
// from where it was measured (analysis::FeedPlanes) to the plane shown.
struct MeasuredData {
    using Pointer = std::shared_ptr<const MeasuredData>;

    QString path;
    QString name;
    double referenceImpedanceOhms{50.0};
    // As the file's option line gave them: "MHz", "RI".
    QString frequencyUnit{};
    QString format{};
    // Every sample with a finite impedance, in ascending frequency; a sample after dropped ones
    // is marked gapBefore, where every trace breaks.
    std::vector<analysis::MeasuredImpedance> points;
    // Samples left out because their impedance is not finite (Γ = 1, an ideal open).
    int droppedCount{};
    // Their frequencies, ascending: holes in the file, which no sample covers in a readout.
    std::vector<double> droppedFrequenciesMHz{};

    // Reads and parses the file; nothing, with the reason in error, when it is refused.
    static auto load(const QString& path, QString& error) -> Pointer;
};

// The one measured file every result view shows (ResultState::measured), owned by
// ResultsController: the file, whether it is shown, and the feed system it was recorded with.
struct MeasuredState {
    MeasuredData::Pointer data{};
    // Show in Measured ▾ and the sweep plots' legend: hiding hides it on every plot.
    bool shown{true};
    // The feed system when the file was loaded or "measured at" last changed: its hash says
    // whether the feed system has changed since; its lines are kept for a later frozen
    // measured-through network (docs/design/feed-chain-order.md §19).
    nec::FeedChainFingerprint feedAtLoad{};

    [[nodiscard]] auto visible() const -> bool { return data && shown; }
};

// How the measured file is shown with these planes.
struct MeasuredShownAs {
    // Moved through the feed system, from the end it was measured at to the other.
    bool moved{};
    // Measured at the radio and shown at the antenna: backed out through the feed system as it
    // is now, which is only an estimate once that differs from what the file went through.
    bool estimate{};
    // An estimate, and the feed system differs from the one recorded with the file.
    bool feedChanged{};
};
[[nodiscard]] auto measuredShownAs(const MeasuredState& measured,
    const analysis::FeedPlanes& planes) -> MeasuredShownAs;
// "estimate: backed out through the current feed system"
[[nodiscard]] auto measuredEstimateText() -> QString;
// The readout's warning, and its tooltip, when the feed system changed since the file was
// loaded.
[[nodiscard]] auto measuredFeedChangedText() -> QString;
[[nodiscard]] auto measuredFeedChangedToolTip() -> QString;
// What Measured ▾ → Info… says: the file, its range, samples, format and Z0, where it was
// measured and how it is shown now. One line each.
[[nodiscard]] auto measuredInfoLines(const MeasuredState& measured,
    const analysis::FeedPlanes& planes) -> QStringList;
// A frequency step with a sign and a unit that suits it: "+5 kHz", "−120 Hz", "+1.25 MHz".
[[nodiscard]] auto formatFrequencyDelta(double deltaMHz) -> QString;

// The measured trace's colour in the plots; the Smith chart, which also draws the feed
// system's part colours, uses chartTraceColor(ChartTrace::Measured) from FeedPartStyle.
[[nodiscard]] auto measuredTraceColor() -> QColor;

// The measured file remembered for each saved model, reloaded when the model opens.
namespace measuredFiles {
[[nodiscard]] auto remembered(const QString& modelPath) -> QString;
void remember(const QString& modelPath, const QString& filePath);
// Forgets the file, where it was measured and its feed system.
void forget(const QString& modelPath);
// Whether the model's measured file was measured at the radio rather than the feedpoint.
[[nodiscard]] auto measuredAtRadio(const QString& modelPath) -> bool;
void rememberMeasuredAtRadio(const QString& modelPath, bool atRadio);
// The feed system recorded with the model's measured file (its hash and canonical lines),
// kept per model and file: nothing for another file or none recorded.
[[nodiscard]] auto feedSystem(const QString& modelPath, const QString& filePath)
    -> std::optional<nec::FeedChainFingerprint>;
void rememberFeedSystem(const QString& modelPath, const QString& filePath,
    const nec::FeedChainFingerprint& fingerprint);
}

}
