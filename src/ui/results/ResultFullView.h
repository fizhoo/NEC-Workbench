#pragma once

#include "ui/analysis/MeasuredMenu.h"

#include "model/FeedChainEdit.h"
#include "ui/analysis/ChainEdit.h"
#include "ui/results/ResultState.h"

#include <QWidget>

#include <functional>

class QLabel;
class QStackedWidget;

namespace necwb::ui {

class CenterViewHeader;
class CurrentDistributionView;
class ImpedanceResultsView;
class Radiation3DView;
class RadiationPatternView;
class RadiationPerformanceView;
class SmithChartView;
class SweepPlotsView;

// One result view with all its controls, shown in the center of the main window in place of
// the geometry. Only the view on screen is kept up to date; the others catch up when shown.
class ResultFullView final : public QWidget {
public:
    ResultFullView(const ResultState& state, QWidget* parent = nullptr);

    void showView(ResultView view);
    // Brings the view on screen up to date with the state.
    void refresh();
    void setBackCallback(std::function<void()> callback);
    // Called with a frequency picked on a plot or in a table.
    void setFrequencyActivatedCallback(std::function<void(double)> callback);
    // What Measured ▾ on the Smith chart and the sweep plots, and the sweep plots' measured
    // legend entry, ask of the one shared measurement.
    void setMeasuredActions(MeasuredActions actions);
    // Called when Show at picks the plane shown on the Smith chart or the sweep plots, with
    // where the measured file was measured, unchanged.
    void setPlaneChangedCallback(
        std::function<void(analysis::ReferencePlane shown, analysis::ReferencePlane measuredAt)>
            callback);
    // Called while a matching part is dragged on the Smith chart, and when the drag ends or is
    // cancelled.
    void setChainEditedCallback(
        std::function<void(model::FeedChain chain, ChainEditStage stage)> callback);
    // The part, or the main line, selected on the Feed page, emphasised on the Smith chart.
    void setFeedSelection(model::FeedSelection selection);
    // A part or the main line selected on the Smith chart, or the selection cleared there.
    void setFeedSelectedCallback(std::function<void(model::FeedSelection)> callback);
    // Hover, both ways between the Smith chart (and its strip) and the Feed page; see
    // SmithChartView.
    void setFeedHighlight(model::FeedSelection selection);
    void setFeedHoveredCallback(std::function<void(model::FeedSelection)> callback);
    // Called after any export from these views, with the Smith chart's note on its range.
    void setExportedCallback(std::function<void(const QString& note)> callback);
    // The Smith chart remembers its range per model for the session.
    void openModel(const QString& modelPath);
    void modelSavedAs(const QString& modelPath);

private:
    struct Page {
        QWidget* widget{};
        AppliedResultState applied;
    };
    [[nodiscard]] auto page(ResultView view) -> Page&;
    void apply();
    void refreshHeader();

    const ResultState& state_;
    std::function<void(const QString&)> exported_;
    ResultView view_{ResultView::Swr};
    CenterViewHeader* header_{};
    QLabel* frequency_{};
    QStackedWidget* pages_{};
    SweepPlotsView* sweep_{};
    RadiationPatternView* pattern_{};
    CurrentDistributionView* currents_{};
    ImpedanceResultsView* impedance_{};
    Radiation3DView* pattern3D_{};
    RadiationPerformanceView* performance_{};
    SmithChartView* smith_{};
    Page sweepPage_;
    Page patternPage_;
    Page currentsPage_;
    Page impedancePage_;
    Page pattern3DPage_;
    Page performancePage_;
    Page smithPage_;
};

}
