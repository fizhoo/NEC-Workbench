#pragma once

#include "analysis/Touchstone.h"

#include <QColor>
#include <QString>

#include <memory>
#include <vector>

namespace necwb::ui {

// A measured .s1p file shown over the model's results: on the Smith chart in full, and as
// SWR on the SWR plots within the model's frequencies. With a feed chain set it is moved from
// where it was measured (analysis::FeedPlanes) to the plane shown.
struct MeasuredData {
    using Pointer = std::shared_ptr<const MeasuredData>;

    QString path;
    QString name;
    double referenceImpedanceOhms{50.0};
    std::vector<analysis::MeasuredImpedance> points;

    // Reads and parses the file; nothing, with the reason in error, when it is refused.
    static auto load(const QString& path, QString& error) -> Pointer;
};

// The measured trace's colour in the plots; the Smith chart, which also draws the feed
// system's part colours, uses chartTraceColor(ChartTrace::Measured) from FeedPartStyle.
[[nodiscard]] auto measuredTraceColor() -> QColor;

// The measured file remembered for each saved model, reloaded when the model opens.
namespace measuredFiles {
[[nodiscard]] auto remembered(const QString& modelPath) -> QString;
void remember(const QString& modelPath, const QString& filePath);
void forget(const QString& modelPath);
// Whether the model's measured file was measured at the radio rather than the feedpoint.
[[nodiscard]] auto measuredAtRadio(const QString& modelPath) -> bool;
void rememberMeasuredAtRadio(const QString& modelPath, bool atRadio);
}

}
