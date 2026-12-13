#pragma once

#include "ui/analysis/MeasuredData.h"
#include "ui/analysis/ResultData.h"

#include <QWidget>

#include <functional>
#include <vector>

class QComboBox;
class QPixmap;
class QToolButton;

namespace necwb::ui {

class SmithChartWidget;

// The feedpoint impedance of the shown solve on an impedance Smith chart normalized to the
// current Z0: one trace per source, the selected frequency marked, live points as hollow
// markers on the last full run's trace, the historical overlay dashed and a measured .s1p
// file dash-dot.
class SmithChartView final : public QWidget {
public:
    explicit SmithChartView(QWidget* parent = nullptr);

    void setResults(ResultData::Pointer data, const QString& runDirectory);
    void setReferenceResults(ResultData::Pointer data, QString label);
    void clearReferenceResults();
    void setReferenceVisible(bool visible);
    void setReferenceImpedance(double ohms);
    void setSelectedFrequency(double frequencyMHz);
    // The feedpoints solved live since the last full run; each shows as a hollow marker.
    void setLivePoints(std::vector<analysis::FeedpointResult> points);
    void setMeasured(MeasuredData::Pointer measured);
    // Called with the frequency of a trace point clicked on the chart.
    void setFrequencyActivatedCallback(std::function<void(double)> callback);
    // Called when Measured… or its ✕ is clicked.
    void setMeasuredCallbacks(std::function<void()> load, std::function<void()> remove);
    // The chart as Image… saves it: the last full run, without live points or their readout.
    [[nodiscard]] auto exportedImage() const -> QPixmap;

private:
    void refreshSources();
    void refreshChart();
    void exportImage();
    void exportData();

    ResultData::Pointer data_{ResultData::empty()};
    ResultData::Pointer referenceData_;
    QString referenceLabel_;
    bool referenceVisible_{};
    // Follows Setup's Z0, which can change after the run without a new one.
    double referenceImpedanceOhms_{50.0};
    std::vector<analysis::FeedpointResult> livePoints_;
    MeasuredData::Pointer measured_;
    std::function<void()> loadMeasured_;
    std::function<void()> removeMeasuredRequested_;
    QComboBox* source_{};
    QToolButton* removeMeasured_{};
    QComboBox* swrCircle_{};
    SmithChartWidget* chart_{};
};

}
