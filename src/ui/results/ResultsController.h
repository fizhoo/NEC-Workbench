#pragma once

#include "model/FeedChainEdit.h"
#include "ui/analysis/ChainEdit.h"
#include "ui/results/LiveSolve.h"
#include "ui/results/ResultState.h"

#include <QPointer>

#include <functional>
#include <vector>

class QWidget;

namespace necwb::ui {

class ResultFullView;
class ResultsColumn;

// Owns the displayed run, its one selected solve and frequency, and keeps the results column,
// the full view and the status bar on them together.
class ResultsController final {
public:
    explicit ResultsController(QWidget* parent);
    // Stops a live solve first: its callbacks reach this controller, and its LiveSolve, a
    // child of the column, outlives it in a window that owns the controller as a member.
    ~ResultsController();
    ResultsController(const ResultsController&) = delete;
    auto operator=(const ResultsController&) -> ResultsController& = delete;

    [[nodiscard]] auto column() const -> ResultsColumn* { return column_; }
    [[nodiscard]] auto fullView() const -> ResultFullView* { return fullView_; }
    // The selected solve of the run (the whole run when its deck solves once).
    [[nodiscard]] auto data() const -> const ResultData::Pointer& { return state_.data; }
    [[nodiscard]] auto referenceImpedanceOhms() const -> double
    {
        return state_.referenceImpedanceOhms;
    }

    // Keeps the selected frequency when the new run has it; otherwise selects minimum SWR.
    // Shows the run's last solve, or keeps the selected one when the run has as many solves.
    void setResults(ResultData::Pointer data, QString context, model::AntennaModel model);
    // Shows one solve (0-based) of a run whose deck solves again after changing the model.
    void setSolve(int solve);
    [[nodiscard]] auto selectedSolve() const -> int { return solve_; }
    // Also forgets the selected frequency, so the next run starts at its minimum SWR.
    void clear();
    void setStale(bool stale);
    void setReference(ResultData::Pointer data, QString label, QString compatibility);
    void clearReference();
    void setReferenceVisible(bool visible);
    void setReferenceImpedance(double ohms);
    void setFrequency(double frequencyMHz);
    void showView(ResultView view);

    // Shows a measured .s1p file on the Smith chart and the sweep plots, remembered for the
    // model when it is saved, with where it was measured (kept as it was) and the feed system
    // now. Returns why the file was refused, empty when it shows.
    auto loadMeasured(const QString& path) -> QString;
    // Forgets the file; where the next one was measured starts at the antenna again.
    void removeMeasured();
    // Load…, from Measured ▾ or File → Load measurement…: picks a file and shows it, or says
    // why it cannot.
    void chooseMeasured(QWidget* parent);
    // Show in Measured ▾ or a click on the sweep plots' legend: on every plot at once.
    void setMeasuredShown(bool shown);
    // Where the measured file was measured: remembered with it, and the feed system recorded
    // again, as the file is now taken to have been measured through it.
    void setMeasuredAt(analysis::ReferencePlane measuredAt);
    [[nodiscard]] auto measured() const -> const MeasuredData::Pointer& { return state_.measured.data; }
    [[nodiscard]] auto measuredState() const -> const MeasuredState& { return state_.measured; }
    [[nodiscard]] auto feedPlanes() const -> const analysis::FeedPlanes& { return state_.feed; }
    // A model was opened or started, its path empty when unsaved or an example: shows the
    // measured file remembered for it, or forgets one that is no longer there.
    void openModel(const QString& modelPath);
    // The model was saved, perhaps under a new name, which then remembers its measured file.
    void modelSavedAs(const QString& modelPath);
    // The deck's feed chain, as saved or while its page is being edited: worked out after the
    // solve, so it needs no new run.
    void setFeedChain(std::optional<model::FeedChain> chain);
    // The chain as the Feed page has it, whose part ids the page's selection and the chart's
    // drags go by: like setFeedChain, but a chain equal to the one shown hands over its ids, so
    // a read of the deck that gave the same network fresh ids never splits them.
    void previewFeedChain(std::optional<model::FeedChain> chain);
    // Called while a matching part is dragged on the Smith chart, with the chain as dragged,
    // and once more when the drag ends or is cancelled: the Feed page previews it, writes it
    // when done, and puts back what it had when cancelled.
    void setFeedChainEditedCallback(
        std::function<void(model::FeedChain chain, ChainEditStage stage)> callback);
    // The part, or the main line, selected on the Feed page, by id: emphasised on the Smith
    // chart, a part with its handles.
    void setFeedSelection(model::FeedSelection selection);
    // Called when a click on the Smith chart selects a part or the main line, or Escape there
    // clears the selection: the Feed page follows.
    void setFeedSelectedCallback(std::function<void(model::FeedSelection)> callback);
    // The part, or the main line, under the pointer on the Feed page, lit on the Smith chart and
    // its strip; and called with what the pointer comes over there, for the Feed page. Hover
    // selects nothing and edits nothing.
    void setFeedHighlight(model::FeedSelection selection);
    void setFeedHoveredCallback(std::function<void(model::FeedSelection)> callback);

    // Solves the deck at one frequency and shows the result as a live point.
    void solveLive(const std::string& generatedDeck, double frequencyMHz,
        const LiveSolve::Solver& solver);
    // A live solve at one frequency, for the results column only: the strip and thumbnails
    // show it, while data(), the full view, exports and overlays keep the last full run. It
    // solves the model as the deck ends, so it shows only while the run's last solve does.
    void setLivePoint(const analysis::AnalysisResult& point, double frequencyMHz);
    // Cancels a live solve and drops the live points, as when the deck changes.
    void clearLivePoints();
    [[nodiscard]] auto hasLivePoints() const -> bool { return !state_.liveFrequenciesMHz.empty(); }
    [[nodiscard]] auto selectedFrequency() const -> std::optional<double> { return state_.frequencyMHz; }
    // Whether the shown values at this frequency are out of date.
    [[nodiscard]] auto isStaleAt(double frequencyMHz) const -> bool;
    // Called when a frequency is picked in the strip.
    void setFrequencySelectedCallback(std::function<void(double)> callback);
    // Called with messages for the status bar: live solves, and exports made while live
    // points show, which export the last full run.
    void setStatusCallback(std::function<void(const QString&)> callback);

    // Called with every frequency in the run and the selected one.
    void setFrequenciesChangedCallback(
        std::function<void(const std::vector<double>&, std::optional<double>)> callback);
    // Called with true to show the full view in the center, false to return to geometry.
    void setShowFullViewCallback(std::function<void(bool)> callback);
    void setChooseReferenceCallback(std::function<void(QWidget*)> callback);
    // Called after every change with what the results column shows (its run with any live
    // points, and the selected frequency) and whether that frequency is out of date.
    void setColumnChangedCallback(std::function<void(const ResultState&, bool)> callback);

private:
    void showSelectedSolve();
    void setMeasured(MeasuredData::Pointer measured);
    // The plane the Smith chart and sweep plots show.
    void setPlanes(analysis::ReferencePlane shown, analysis::ReferencePlane measuredAt);
    // Records the feed system as it is now with the measured file, and remembers it, with where
    // it was measured, for a saved model.
    void recordMeasuredFeed();
    void rememberMeasured();
    // Gives the center views the live feedpoints, while the last solve is shown.
    void showLiveFeedpoints();
    void keepOrPickFrequency();
    [[nodiscard]] auto showingLastSolve() const -> bool { return solve_ >= solveCount_ - 1; }
    void refresh();
    void refreshStrip();

    ResultState state_;
    // The whole run, every solve, and its last solve, which live points belong to.
    ResultData::Pointer run_{ResultData::empty()};
    ResultData::Pointer lastSolveData_{ResultData::empty()};
    int solveCount_{};
    int solve_{};
    // What the results column shows: the full run with any live points merged in.
    ResultState columnState_;
    // The full run with the live points in place of its own at their frequencies.
    analysis::AnalysisResult merged_;
    ResultData::Pointer mergedData_;
    // The feedpoints of every live solve since the last full run.
    std::vector<analysis::FeedpointResult> liveFeedpoints_;
    int columnVersion_{};
    std::vector<double> frequencies_;
    QString modelPath_;
    ResultsColumn* column_{};
    ResultFullView* fullView_{};
    std::function<void(const std::vector<double>&, std::optional<double>)> frequenciesChanged_;
    std::function<void(bool)> showFullView_;
    std::function<void(double)> frequencySelected_;
    std::function<void(const QString&)> status_;
    std::function<void(const ResultState&, bool)> columnChanged_;
    QPointer<LiveSolve> liveSolve_;
};

}
