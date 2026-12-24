#pragma once

#include "analysis/FeedChain.h"
#include "model/FeedChainEdit.h"
#include "analysis/FrequencyBands.h"
#include "ui/analysis/MeasuredData.h"
#include "ui/analysis/ResultData.h"
#include "ui/analysis/SmithChartWidget.h"

#include <QWidget>

#include <functional>
#include <map>
#include <optional>
#include <vector>

class QAction;
class QComboBox;
class QPixmap;
class QToolButton;

namespace necwb::ui {

class SmithChartWidget;

// The feedpoint impedance of the shown solve on an impedance Smith chart normalized to the
// current Z0: one trace per source, the selected frequency marked, live points as hollow
// markers on the last full run's trace, the historical overlay dashed and a measured .s1p
// file dash-dot. With a feed chain set, every trace can be shown at the radio instead of the
// feedpoint, the measured file moved to the same plane from where it was measured, and the
// chain's path at At: is drawn part by part, a matching part's end draggable to change its
// value. A range (all, an amateur band the solve reaches, or a custom range) limits
// every trace to its frequencies; it is remembered per model for the session.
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
    // The feed chain and the planes; the Plane and Measured at combos show with a chain.
    void setFeedPlanes(analysis::FeedPlanes planes);
    // The part, or the main line, selected on the Feed page: its path is drawn heavier.
    void setFeedSelection(model::FeedSelection selection);
    // Called as a matching part is dragged on the chart: the chain at each step, then when the
    // drag is done; when it is cancelled, the chain is the one shown, unchanged.
    void setChainEditedCallback(
        std::function<void(model::FeedChain chain, ChainEditStage stage)> callback);
    // Called with the plane to show and where the measured file was measured, as picked.
    void setPlaneChangedCallback(
        std::function<void(analysis::ReferencePlane shown, analysis::ReferencePlane measuredAt)>
            callback);
    // Another model, by its path (empty while untitled): its range for this session, or all.
    void openModel(const QString& modelPath);
    // The model saved under another path keeps its range.
    void modelSavedAs(const QString& modelPath);
    // Called with the frequency of a trace point clicked on the chart.
    void setFrequencyActivatedCallback(std::function<void(double)> callback);
    // Called when Measured ▾ Load… or Remove is chosen.
    void setMeasuredCallbacks(std::function<void()> load, std::function<void()> remove);
    // Called after Image… or CSV… saved a file, with a note naming the range when it is not
    // every frequency.
    void setExportedCallback(std::function<void(const QString& note)> callback);
    // The chart as Image… saves it, at its zoom: the last full run in range, without live
    // points or their readout.
    [[nodiscard]] auto exportedImage() const -> QPixmap;

private:
    struct RangeChoice {
        QString key;
        std::optional<analysis::FrequencySpan> custom;
    };

    void refreshSources();
    void refreshPlaneControls();
    // The source the chain feeds, among the run's and the live feedpoints.
    [[nodiscard]] auto fedSource() const -> std::optional<std::pair<int, int>>;
    // A feedpoint at the plane shown, with the chain's loss when it is the fed source; nothing
    // where the chain cannot be worked out.
    [[nodiscard]] auto shownPoint(const analysis::FeedpointResult& point,
        const std::optional<std::pair<int, int>>& fed) const -> std::optional<SmithPoint>;
    void refreshChart();
    // The chain's path at At: for the fed source, part by part.
    void refreshPath();
    void pathDragged(int part, std::optional<std::complex<double>> target, ChainEditStage stage);
    // Rebuilds the range combo for the shown solve; a remembered band it does not reach shows
    // as all until a solve reaches it again.
    void refreshRanges();
    void rangePicked();
    [[nodiscard]] auto chooseCustomRange() -> std::optional<analysis::FrequencySpan>;
    [[nodiscard]] auto shownRange() const -> std::optional<analysis::FrequencySpan>;
    [[nodiscard]] auto rangeNote() const -> QString;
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
    analysis::FeedPlanes feed_;
    std::function<void(analysis::ReferencePlane, analysis::ReferencePlane)> planeChanged_;
    std::function<void(model::FeedChain, ChainEditStage)> chainEdited_;
    double selectedFrequencyMHz_{};
    // The chain's path as drawn: the parts, and where each one starts.
    std::vector<analysis::ChainPathSegment> path_;
    model::FeedSelection selection_;
    // The chain a drag under way began from.
    std::optional<model::FeedChain> dragStart_;
    std::function<void()> loadMeasured_;
    std::function<void()> removeMeasuredRequested_;
    std::function<void(const QString&)> exported_;
    // The model's chosen range, and every model's this session by path.
    QString modelPath_;
    RangeChoice choice_;
    std::map<QString, RangeChoice> choices_;
    QComboBox* source_{};
    QComboBox* plane_{};
    QAction* measuredAtFeedpoint_{};
    QAction* measuredAtRadio_{};
    QComboBox* range_{};
    QToolButton* fit_{};
    QToolButton* measuredButton_{};
    QAction* removeMeasured_{};
    QComboBox* swrCircle_{};
    SmithChartWidget* chart_{};
};

}
