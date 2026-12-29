#pragma once

#include "analysis/FeedChain.h"
#include "model/AntennaModel.h"
#include "ui/analysis/MeasuredData.h"
#include "ui/analysis/ResultData.h"

#include <QString>

#include <optional>
#include <vector>

namespace necwb::ui {

// The result views a run can open, as a thumbnail or in the center of the main window.
enum class ResultView {
    Swr,
    Azimuth,
    Elevation,
    Currents,
    ImpedanceTable,
    CurrentsAlongWire,
    CurrentsTable,
    Pattern3D,
    Performance,
    SmithChart
};

// What every result view shows. The versions change with the run and with the overlay, so a
// view that was off screen can tell what it missed.
struct ResultState {
    ResultData::Pointer data{ResultData::empty()};
    QString context;
    model::AntennaModel model;
    std::optional<double> frequencyMHz;
    ResultData::Pointer reference;
    QString referenceLabel;
    bool referenceVisible{};
    double referenceImpedanceOhms{50.0};
    bool stale{};
    // Frequencies solved live since the last full run. Only the results column sees them; the
    // data it is given then holds the live points in place of the full run's.
    std::vector<double> liveFrequenciesMHz;
    // No full run yet: the data is live points only.
    bool liveOnly{};
    // The feedpoints of those live solves, for the views in the center that mark them over
    // the full run; empty while an earlier solve is shown.
    std::vector<analysis::FeedpointResult> liveFeedpoints;
    int liveVersion{};
    // The one measured .s1p file, shown over every solve until it is removed or hidden, with
    // the feed system recorded with it.
    MeasuredState measured;
    int measuredVersion{};
    // The deck's feed chain, the plane the Smith chart and SWR plots show, and where the
    // measured file was measured.
    analysis::FeedPlanes feed;
    int feedVersion{};
    // The last full run, for the sweep curve, which live points never change.
    ResultData::Pointer fullRunData;
    int fullRunVersion{};
    int dataVersion{};
    int referenceVersion{};
};

// What one view was last given.
struct AppliedResultState {
    int dataVersion{-1};
    int referenceVersion{-1};
    int liveVersion{-1};
    int measuredVersion{-1};
    int feedVersion{-1};
    std::optional<double> frequencyMHz;
    std::optional<double> referenceImpedanceOhms;
};

// Gives a view only what changed since it was last brought up to date.
template <typename View>
void applyResultState(View& view, AppliedResultState& applied, const ResultState& state)
{
    if (applied.dataVersion != state.dataVersion) {
        if constexpr (requires { view.setModel(state.model); }) view.setModel(state.model);
        view.setResults(state.data, state.context);
        // New results reset what the view selected and its Z0.
        applied.dataVersion = state.dataVersion;
        applied.frequencyMHz.reset();
        applied.referenceImpedanceOhms.reset();
    }
    if constexpr (requires { view.setReferenceResults(state.reference, state.referenceLabel); }) {
        if (applied.referenceVersion != state.referenceVersion) {
            if (state.reference) view.setReferenceResults(state.reference, state.referenceLabel);
            else view.clearReferenceResults();
            view.setReferenceVisible(state.referenceVisible);
            applied.referenceVersion = state.referenceVersion;
        }
    }
    if constexpr (requires { view.setLivePoints(state.liveFeedpoints); }) {
        if (applied.liveVersion != state.liveVersion) {
            view.setLivePoints(state.liveFeedpoints);
            applied.liveVersion = state.liveVersion;
        }
    }
    if constexpr (requires { view.setMeasured(state.measured); }) {
        if (applied.measuredVersion != state.measuredVersion) {
            view.setMeasured(state.measured);
            applied.measuredVersion = state.measuredVersion;
        }
    }
    if constexpr (requires { view.setFeedPlanes(state.feed); }) {
        if (applied.feedVersion != state.feedVersion) {
            view.setFeedPlanes(state.feed);
            applied.feedVersion = state.feedVersion;
        }
    }
    if constexpr (requires { view.setReferenceImpedance(state.referenceImpedanceOhms); }) {
        if (applied.referenceImpedanceOhms != state.referenceImpedanceOhms) {
            view.setReferenceImpedance(state.referenceImpedanceOhms);
            applied.referenceImpedanceOhms = state.referenceImpedanceOhms;
        }
    }
    if (state.frequencyMHz && applied.frequencyMHz != state.frequencyMHz) {
        view.setSelectedFrequency(*state.frequencyMHz);
        applied.frequencyMHz = state.frequencyMHz;
    }
}

}
