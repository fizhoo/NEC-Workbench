#pragma once

#include "ui/analysis/ResultData.h"

#include <QWidget>

#include <functional>
#include <vector>

class QComboBox;

namespace necwb::ui {

class SmithChartWidget;

// The feedpoint impedance of the shown solve on an impedance Smith chart normalized to the
// current Z0: one trace per source, the selected frequency marked, live points as hollow
// markers on the last full run's trace, and the historical overlay dashed.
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
    // Called with the frequency of a trace point clicked on the chart.
    void setFrequencyActivatedCallback(std::function<void(double)> callback);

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
    QComboBox* source_{};
    QComboBox* swrCircle_{};
    SmithChartWidget* chart_{};
};

}
