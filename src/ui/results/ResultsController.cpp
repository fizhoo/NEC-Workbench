#include "ui/results/ResultsController.h"

#include "analysis/FrequencyComparison.h"
#include "analysis/ResultSummary.h"
#include "analysis/SolveGroups.h"
#include "ui/DisplayFormat.h"
#include "ui/analysis/HistoricalOverlayControl.h"
#include "ui/results/KeyNumberStrip.h"
#include "ui/results/ResultFullView.h"
#include "ui/results/ResultsColumn.h"
#include "ui/results/SolveSelector.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>

#include <algorithm>

namespace necwb::ui {
namespace {

auto resultFrequencies(const analysis::AnalysisResult& result) -> std::vector<double>
{
    std::vector<double> frequencies;
    const auto add = [&frequencies](const auto& values) {
        for (const auto& value : values) frequencies.push_back(value.frequencyMHz);
    };
    add(result.feedpoints);
    add(result.currents);
    add(result.radiation);
    std::ranges::sort(frequencies);
    const auto duplicates = std::ranges::unique(frequencies, nearlyEqual);
    frequencies.erase(duplicates.begin(), duplicates.end());
    return frequencies;
}

// Puts one frequency's values from a live solve in place of the run's own.
template <typename Values>
void replaceAt(Values& values, const Values& replacement, double frequencyMHz)
{
    std::erase_if(values, [frequencyMHz](const auto& value) {
        return nearlyEqual(value.frequencyMHz, frequencyMHz);
    });
    for (auto value : replacement) {
        // The solver prints the frequency rounded; keep the one asked for.
        value.frequencyMHz = frequencyMHz;
        values.push_back(std::move(value));
    }
    std::ranges::stable_sort(values, std::less{},
        [](const auto& value) { return value.frequencyMHz; });
}

}

ResultsController::ResultsController(QWidget* parent)
{
    column_ = new ResultsColumn(columnState_, parent);
    fullView_ = new ResultFullView(state_, parent);
    const auto open = [this](ResultView view) { showView(view); };
    column_->setOpenViewCallback(open);
    column_->strip()->setOpenViewCallback(open);
    column_->strip()->setFrequencyChangedCallback([this](double frequency) {
        setFrequency(frequency);
        if (frequencySelected_) frequencySelected_(frequency);
    });
    column_->strip()->solveSelector()->setSolveChangedCallback([this](int solve) {
        setSolve(solve);
    });
    column_->overlay()->setVisibilityChangedCallback([this](bool visible) {
        state_.referenceVisible = visible;
        ++state_.referenceVersion;
        refresh();
    });
    state_.referenceVisible = column_->overlay()->isChecked();
    fullView_->setFrequencyActivatedCallback([this](double frequency) {
        setFrequency(frequency);
    });
    fullView_->setBackCallback([this] { if (showFullView_) showFullView_(false); });
    fullView_->setMeasuredActions({
        [this] { chooseMeasured(fullView_); },
        [this](bool shown) { setMeasuredShown(shown); },
        [this](analysis::ReferencePlane measuredAt) { setMeasuredAt(measuredAt); },
        [this] { removeMeasured(); },
    });
    fullView_->setPlaneChangedCallback(
        [this](analysis::ReferencePlane shown, analysis::ReferencePlane measuredAt) {
            setPlanes(shown, measuredAt);
        });
    fullView_->setExportedCallback([this](const QString& note) {
        QStringList parts;
        if (!note.isEmpty()) parts.push_back(QObject::tr("Exported %1.").arg(note));
        if (hasLivePoints())
            parts.push_back(QObject::tr("Exported the last full run; live values are display-only."));
        if (!parts.isEmpty() && status_) status_(parts.join(QLatin1Char(' ')));
    });
    liveSolve_ = new LiveSolve(column_);
    liveSolve_->setStatusCallback([this](const QString& message) { if (status_) status_(message); });
    liveSolve_->setFinishedCallback([this](const auto& point, double frequency) {
        setLivePoint(point, frequency);
    });
}

ResultsController::~ResultsController()
{
    if (liveSolve_) liveSolve_->shutdown();
}

void ResultsController::setResults(ResultData::Pointer data, QString context,
    model::AntennaModel model)
{
    run_ = data ? std::move(data) : ResultData::empty();
    const auto previousSolveCount = solveCount_;
    solveCount_ = analysis::solveCount(run_->result());
    if (solveCount_ != previousSolveCount || solve_ >= solveCount_)
        solve_ = std::max(0, solveCount_ - 1);
    lastSolveData_ = solveCount_ > 1
        ? ResultData::make(analysis::resultForSolve(run_->result(), solveCount_ - 1)) : run_;
    state_.context = std::move(context);
    state_.model = std::move(model);
    state_.referenceImpedanceOhms = run_->result().referenceImpedanceOhms;
    state_.stale = false;
    state_.liveFrequenciesMHz.clear();
    state_.liveOnly = false;
    liveFeedpoints_.clear();
    showSelectedSolve();
}

void ResultsController::setSolve(int solve)
{
    if (solve == solve_ || solve < 0 || solve >= solveCount_) return;
    solve_ = solve;
    showSelectedSolve();
}

void ResultsController::showSelectedSolve()
{
    state_.data = showingLastSolve() ? lastSolveData_
        : ResultData::make(analysis::resultForSolve(run_->result(), solve_));
    ++state_.dataVersion;
    ++columnVersion_;
    column_->strip()->solveSelector()->setSolves(run_->result(), solve_);
    keepOrPickFrequency();
    showLiveFeedpoints();
    refresh();
}

void ResultsController::showLiveFeedpoints()
{
    state_.liveFeedpoints = showingLastSolve() ? liveFeedpoints_
                                               : std::vector<analysis::FeedpointResult>{};
    ++state_.liveVersion;
}

void ResultsController::keepOrPickFrequency()
{
    frequencies_ = resultFrequencies(state_.data->result());
    const auto kept = state_.frequencyMHz && std::ranges::any_of(frequencies_,
        [selected = *state_.frequencyMHz](double value) { return nearlyEqual(value, selected); });
    if (kept) return;
    const auto summary = frequencies_.empty() ? analysis::ResultSummary{}
        : analysis::summarizeResults(state_.data->result(), frequencies_.front());
    state_.frequencyMHz = summary.minimumSwr ? std::optional{summary.minimumSwr->frequencyMHz}
        : frequencies_.empty() ? std::nullopt : std::optional{frequencies_.front()};
}

void ResultsController::clear()
{
    state_.frequencyMHz.reset();
    setResults(nullptr, {}, {});
}

void ResultsController::setStale(bool stale)
{
    if (state_.stale == stale) return;
    state_.stale = stale;
    refresh();
}

void ResultsController::setLivePoint(const analysis::AnalysisResult& point, double frequencyMHz)
{
    if (state_.liveFrequenciesMHz.empty()) {
        merged_ = lastSolveData_->result();
        state_.liveOnly = !analysis::hasUsableResults(merged_);
    }
    const auto latest = analysis::lastSolve(point);
    replaceAt(merged_.feedpoints, latest.feedpoints, frequencyMHz);
    replaceAt(merged_.currents, latest.currents, frequencyMHz);
    replaceAt(merged_.radiation, latest.radiation, frequencyMHz);
    mergedData_ = ResultData::make(merged_);
    replaceAt(liveFeedpoints_, latest.feedpoints, frequencyMHz);
    showLiveFeedpoints();
    if (std::ranges::none_of(state_.liveFrequenciesMHz,
            [frequencyMHz](double live) { return nearlyEqual(live, frequencyMHz); })) {
        state_.liveFrequenciesMHz.push_back(frequencyMHz);
    }
    if (!state_.frequencyMHz) state_.frequencyMHz = frequencyMHz;
    ++columnVersion_;
    refresh();
}

void ResultsController::solveLive(const std::string& generatedDeck, double frequencyMHz,
    const LiveSolve::Solver& solver)
{
    liveSolve_->start(generatedDeck, frequencyMHz, solver);
}

void ResultsController::clearLivePoints()
{
    liveSolve_->cancel();
    if (state_.liveFrequenciesMHz.empty()) return;
    state_.liveFrequenciesMHz.clear();
    state_.liveOnly = false;
    mergedData_.reset();
    liveFeedpoints_.clear();
    showLiveFeedpoints();
    ++columnVersion_;
    refresh();
}

auto ResultsController::isStaleAt(double frequencyMHz) const -> bool
{
    const auto live = showingLastSolve() && std::ranges::any_of(state_.liveFrequenciesMHz,
        [frequencyMHz](double value) { return nearlyEqual(value, frequencyMHz); });
    return !live && state_.stale;
}

void ResultsController::setFrequencySelectedCallback(std::function<void(double)> callback)
{
    frequencySelected_ = std::move(callback);
}

void ResultsController::setStatusCallback(std::function<void(const QString&)> callback)
{
    status_ = std::move(callback);
}

void ResultsController::setReference(ResultData::Pointer data, QString label,
    QString compatibility)
{
    column_->overlay()->setSelection(label, std::move(compatibility));
    if (state_.reference == data && state_.referenceLabel == label) return;
    state_.reference = std::move(data);
    state_.referenceLabel = std::move(label);
    ++state_.referenceVersion;
    refresh();
}

void ResultsController::clearReference()
{
    column_->overlay()->clearSelection();
    if (!state_.reference) return;
    state_.reference.reset();
    state_.referenceLabel.clear();
    ++state_.referenceVersion;
    refresh();
}

void ResultsController::setReferenceVisible(bool visible)
{
    column_->overlay()->setChecked(visible);
}

void ResultsController::setReferenceImpedance(double ohms)
{
    state_.referenceImpedanceOhms = ohms;
    refresh();
}

void ResultsController::setFrequency(double frequencyMHz)
{
    if (state_.frequencyMHz && nearlyEqual(*state_.frequencyMHz, frequencyMHz)) return;
    state_.frequencyMHz = frequencyMHz;
    refresh();
}

void ResultsController::showView(ResultView view)
{
    fullView_->showView(view);
    if (showFullView_) showFullView_(true);
}

auto ResultsController::loadMeasured(const QString& path) -> QString
{
    QString error;
    auto data = MeasuredData::load(path, error);
    if (!data) return error;
    if (status_) {
        status_(QObject::tr("Showing %1: %n point(s) from %2 to %3 MHz, measured against %4", nullptr,
            static_cast<int>(data->points.size()))
                .arg(data->name, formatDecimal(data->points.front().frequencyMHz),
                    formatDecimal(data->points.back().frequencyMHz),
                    formatReferenceImpedance(data->referenceImpedanceOhms)));
    }
    // A new file, or one in place of another, is shown; it keeps where the last one was
    // measured, and that is saved with it, so this session and the next agree.
    state_.measured.shown = true;
    setMeasured(std::move(data));
    recordMeasuredFeed();
    rememberMeasured();
    return {};
}

void ResultsController::removeMeasured()
{
    measuredFiles::forget(modelPath_);
    setMeasured(nullptr);
    // The next file starts measured at the antenna, as it does after reopening.
    setPlanes(state_.feed.shown, analysis::ReferencePlane::Feedpoint);
}

void ResultsController::setMeasuredShown(bool shown)
{
    if (!state_.measured.data || state_.measured.shown == shown) return;
    state_.measured.shown = shown;
    ++state_.measuredVersion;
    refresh();
}

void ResultsController::setMeasuredAt(analysis::ReferencePlane measuredAt)
{
    if (state_.feed.measuredAt == measuredAt) return;
    setPlanes(state_.feed.shown, measuredAt);
    if (!state_.measured.data) return;
    recordMeasuredFeed();
    rememberMeasured();
}

void ResultsController::recordMeasuredFeed()
{
    if (!state_.measured.data) return;
    state_.measured.feedAtLoad = nec::feedChainFingerprint(state_.feed.chain);
    ++state_.measuredVersion;
    refresh();
}

void ResultsController::rememberMeasured()
{
    if (!state_.measured.data) return;
    measuredFiles::remember(modelPath_, state_.measured.data->path);
    measuredFiles::rememberMeasuredAtRadio(modelPath_,
        state_.feed.measuredAt == analysis::ReferencePlane::Radio);
    measuredFiles::rememberFeedSystem(modelPath_, state_.measured.data->path,
        state_.measured.feedAtLoad);
}

void ResultsController::openModel(const QString& modelPath)
{
    modelPath_ = modelPath;
    fullView_->openModel(modelPath);
    setMeasured(nullptr);
    setPlanes(analysis::ReferencePlane::Feedpoint, measuredFiles::measuredAtRadio(modelPath)
            ? analysis::ReferencePlane::Radio : analysis::ReferencePlane::Feedpoint);
    const auto remembered = measuredFiles::remembered(modelPath);
    if (remembered.isEmpty()) return;
    QString error = QObject::tr("it is no longer there");
    auto data = QFileInfo::exists(remembered) ? MeasuredData::load(remembered, error) : nullptr;
    if (!data) {
        measuredFiles::forget(modelPath);
        if (status_) {
            status_(QObject::tr("Forgot the measured file %1: %2")
                .arg(QFileInfo(remembered).fileName(), error));
        }
        return;
    }
    const auto feed = measuredFiles::feedSystem(modelPath, remembered);
    state_.measured.shown = true;
    setMeasured(std::move(data));
    if (feed) {
        state_.measured.feedAtLoad = *feed;
        ++state_.measuredVersion;
        refresh();
    } else {
        // Saved before the feed system was kept with the file: the deck's, as it opens.
        recordMeasuredFeed();
        rememberMeasured();
    }
}

void ResultsController::modelSavedAs(const QString& modelPath)
{
    if (modelPath == modelPath_) return;
    modelPath_ = modelPath;
    fullView_->modelSavedAs(modelPath);
    // The saved model replaces whatever was at that path, measured file association included.
    if (state_.measured.data) {
        rememberMeasured();
    } else {
        measuredFiles::forget(modelPath_);
    }
}

void ResultsController::setFeedChain(std::optional<model::FeedChain> chain)
{
    if (chain && chain->empty()) chain.reset();
    if (state_.feed.chain == chain) return;
    state_.feed.chain = std::move(chain);
    ++state_.feedVersion;
    refresh();
}

void ResultsController::previewFeedChain(std::optional<model::FeedChain> chain)
{
    if (chain && chain->empty()) chain.reset();
    // The same network with the page's ids: nothing to work out again, but the chart's paths
    // take the ids.
    if (chain && state_.feed.chain && model::adoptPartIds(*state_.feed.chain, *chain)) {
        ++state_.feedVersion;
        refresh();
        return;
    }
    setFeedChain(std::move(chain));
}

void ResultsController::setFeedChainEditedCallback(
    std::function<void(model::FeedChain, ChainEditStage)> callback)
{
    fullView_->setChainEditedCallback(std::move(callback));
}

void ResultsController::setFeedSelection(model::FeedSelection selection)
{
    fullView_->setFeedSelection(selection);
}

void ResultsController::setFeedSelectedCallback(std::function<void(model::FeedSelection)> callback)
{
    fullView_->setFeedSelectedCallback(std::move(callback));
}

void ResultsController::setFeedHighlight(model::FeedSelection selection)
{
    fullView_->setFeedHighlight(selection);
}

void ResultsController::setFeedHoveredCallback(std::function<void(model::FeedSelection)> callback)
{
    fullView_->setFeedHoveredCallback(std::move(callback));
}

void ResultsController::setPlanes(analysis::ReferencePlane shown,
    analysis::ReferencePlane measuredAt)
{
    if (state_.feed.shown == shown && state_.feed.measuredAt == measuredAt) return;
    state_.feed.shown = shown;
    state_.feed.measuredAt = measuredAt;
    ++state_.feedVersion;
    refresh();
}

void ResultsController::setMeasured(MeasuredData::Pointer measured)
{
    if (!measured && !state_.measured.data) return;
    state_.measured.data = std::move(measured);
    if (!state_.measured.data) state_.measured.feedAtLoad = {};
    ++state_.measuredVersion;
    refresh();
}

void ResultsController::chooseMeasured(QWidget* parent)
{
    if (parent == nullptr) parent = fullView_;
    const auto folder = state_.measured.data ? QFileInfo(state_.measured.data->path).path()
        : modelPath_.isEmpty() ? QString{} : QFileInfo(modelPath_).path();
    const auto path = QFileDialog::getOpenFileName(parent, QObject::tr("Load Measurement"),
        folder, QObject::tr("Touchstone one-port (*.s1p *.S1P);;All files (*)"));
    if (path.isEmpty()) return;
    if (const auto error = loadMeasured(path); !error.isEmpty()) {
        QMessageBox::warning(parent, QObject::tr("Measured File Not Shown"),
            QObject::tr("%1 cannot be shown.\n\n%2").arg(QFileInfo(path).fileName(), error));
    }
}

void ResultsController::setFrequenciesChangedCallback(
    std::function<void(const std::vector<double>&, std::optional<double>)> callback)
{
    frequenciesChanged_ = std::move(callback);
}

void ResultsController::setShowFullViewCallback(std::function<void(bool)> callback)
{
    showFullView_ = std::move(callback);
}

void ResultsController::setChooseReferenceCallback(std::function<void(QWidget*)> callback)
{
    column_->overlay()->setChooseRequestedCallback(std::move(callback));
}

void ResultsController::refresh()
{
    columnState_ = state_;
    if (!showingLastSolve()) {
        columnState_.liveFrequenciesMHz.clear();
        columnState_.liveOnly = false;
    } else if (mergedData_ && !state_.liveFrequenciesMHz.empty()) {
        columnState_.data = mergedData_;
    }
    columnState_.dataVersion = columnVersion_;
    columnState_.fullRunData = state_.data;
    // Its own numbering, apart from the column's, so a view never mistakes one for the other.
    columnState_.fullRunVersion = -1 - state_.dataVersion;
    frequencies_ = resultFrequencies(columnState_.data->result());
    refreshStrip();
    column_->refresh();
    fullView_->refresh();
    if (frequenciesChanged_) frequenciesChanged_(frequencies_, state_.frequencyMHz);
    if (columnChanged_)
        columnChanged_(columnState_, state_.frequencyMHz && isStaleAt(*state_.frequencyMHz));
}

void ResultsController::setColumnChangedCallback(
    std::function<void(const ResultState&, bool)> callback)
{
    columnChanged_ = std::move(callback);
    refresh();
}

void ResultsController::refreshStrip()
{
    auto* strip = column_->strip();
    strip->setFrequencies(frequencies_, state_.frequencyMHz);
    auto summary = state_.frequencyMHz
        ? analysis::summarizeResults(columnState_.data->result(), *state_.frequencyMHz,
              std::nullopt, state_.referenceImpedanceOhms)
        : analysis::ResultSummary{};
    // Band minimum and peak are over the sweep, so they stay the last full run's.
    if (columnState_.data != state_.data && !state_.liveOnly && state_.frequencyMHz) {
        const auto full = analysis::summarizeResults(state_.data->result(), *state_.frequencyMHz,
            std::nullopt, state_.referenceImpedanceOhms);
        summary.minimumSwr = full.minimumSwr;
        summary.peakGain = full.peakGain;
    } else if (state_.liveOnly) {
        summary.minimumSwr.reset();
        summary.peakGain.reset();
    }
    strip->setSummary(summary, state_.referenceImpedanceOhms);
    // Both ends of the feed system, for the source it feeds: the end Show at picks first.
    std::optional<KeyNumberStrip::FeedEnds> ends;
    const auto& feed = state_.feed;
    const auto& feedpoints = columnState_.data->result().feedpoints;
    const auto fed = feed.hasChain() ? analysis::fedSource(*feed.chain, feedpoints) : std::nullopt;
    const auto z0 = state_.referenceImpedanceOhms;
    const auto atRadio = [&](const analysis::FeedpointResult& point) {
        return analysis::impedanceAtPlane(*feed.chain, point.frequencyMHz, z0, point.impedance,
            analysis::ReferencePlane::Feedpoint, analysis::ReferencePlane::Radio);
    };
    if (fed && state_.frequencyMHz) {
        const auto fedSummary = analysis::summarizeResults(columnState_.data->result(),
            *state_.frequencyMHz, analysis::FeedpointIdentity{fed->first, fed->second}, z0);
        const auto& point = fedSummary.selectedFeedpoint;
        const auto radio = point
            ? analysis::impedanceAtPlane(*feed.chain, point->frequencyMHz, z0, point->impedance,
                  analysis::ReferencePlane::Feedpoint, analysis::ReferencePlane::Radio)
            : std::nullopt;
        if (point && radio) {
            const auto showRadio = feed.atRadio();
            const auto antennaSwr = analysis::standingWaveRatio(point->impedance, z0);
            const auto radioSwr = analysis::standingWaveRatio(*radio, z0);
            ends = KeyNumberStrip::FeedEnds{showRadio, showRadio ? *radio : point->impedance,
                showRadio ? radioSwr : antennaSwr, showRadio ? antennaSwr : radioSwr,
                analysis::feedChainLossDb(*feed.chain, point->frequencyMHz, z0, point->impedance),
                std::nullopt};
            // The band's minimum at that end: over the full run, as the summary's is.
            if (!state_.liveOnly) {
                for (const auto& sample : state_.data->result().feedpoints) {
                    if (std::pair{sample.wireTag, sample.segment} != *fed) continue;
                    const auto shown = showRadio ? atRadio(sample) : std::optional{sample.impedance};
                    if (!shown) continue;
                    const auto swr = analysis::standingWaveRatio(*shown, z0);
                    if (!ends->minimumSwr || swr < ends->minimumSwr->swr) {
                        ends->minimumSwr = analysis::MinimumSwrSummary{sample.frequencyMHz,
                            {sample.wireTag, sample.segment}, swr};
                    }
                }
            }
        }
    }
    strip->setFeedEnds(ends);
    strip->setStale(state_.frequencyMHz && isStaleAt(*state_.frequencyMHz));
}

}
