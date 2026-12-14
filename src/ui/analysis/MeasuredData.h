#pragma once

#include "analysis/Touchstone.h"

#include <QColor>
#include <QString>

#include <memory>
#include <vector>

namespace necwb::ui {

// A measured .s1p file shown over the model's results: on the Smith chart in full, and as
// SWR on the SWR plots within the model's frequencies. It is drawn at the plane where it was
// measured; nothing moves it to the feedpoint.
struct MeasuredData {
    using Pointer = std::shared_ptr<const MeasuredData>;

    QString path;
    QString name;
    double referenceImpedanceOhms{50.0};
    std::vector<analysis::MeasuredImpedance> points;

    // Reads and parses the file; nothing, with the reason in error, when it is refused.
    static auto load(const QString& path, QString& error) -> Pointer;
};

// One colour and line style for the measured trace in every view.
[[nodiscard]] auto measuredTraceColor() -> QColor;

// The measured file remembered for each saved model, reloaded when the model opens.
namespace measuredFiles {
[[nodiscard]] auto remembered(const QString& modelPath) -> QString;
void remember(const QString& modelPath, const QString& filePath);
void forget(const QString& modelPath);
}

}
