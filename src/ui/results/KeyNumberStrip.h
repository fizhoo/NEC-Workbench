#pragma once

#include "analysis/ResultSummary.h"
#include "ui/results/ResultState.h"

#include <QWidget>

#include <complex>
#include <functional>
#include <vector>

class QComboBox;
class QLabel;

namespace necwb::ui {

class ElidedLabel;
class SolveSelector;

// The selected frequency and the numbers at it: R, X, SWR, gain with its direction, F/B and
// F/R, with the band's minimum SWR and peak gain on a second line. With a feed system, R, X, SWR
// and the minimum SWR are those of the end "Show at" picks, labelled with it ("SWR at radio
// 1.08"), and the other end's SWR is beside it, small ("antenna 32.8"), with the chain loss when
// it is 1 dB or more. The frequency selector here is the only one, and so is the solve selector
// beside it; every result view follows them.
class KeyNumberStrip final : public QWidget {
public:
    explicit KeyNumberStrip(QWidget* parent = nullptr);

    void setFrequencies(const std::vector<double>& frequenciesMHz,
        std::optional<double> selectedMHz);
    void setSummary(const analysis::ResultSummary& summary, double referenceImpedanceOhms);
    // Both ends of the feed system, for the source it feeds, at the selected frequency.
    struct FeedEnds {
        // The end "Show at" picks: the radio, else the antenna.
        bool atRadio{};
        std::complex<double> shownImpedance;
        double shownSwr{};
        // The other end's SWR.
        double otherSwr{};
        std::optional<double> chainLossDb;
        // The lowest SWR over the sweep at the end shown.
        std::optional<analysis::MinimumSwrSummary> minimumSwr;
    };
    // After each setSummary: R, X, SWR and Min SWR at the end shown, labelled, with the other
    // end's SWR beside it; nothing without a feed system, which keeps the summary's own.
    void setFeedEnds(const std::optional<FeedEnds>& ends);
    void setStale(bool stale);
    void setFrequencyChangedCallback(std::function<void(double)> callback);
    // Clicking a number opens the view it comes from.
    void setOpenViewCallback(std::function<void(ResultView)> callback);
    // Beside the frequency, shown only for a run that solves again after a model change.
    [[nodiscard]] auto solveSelector() const -> SolveSelector* { return solve_; }

protected:
    auto eventFilter(QObject* watched, QEvent* event) -> bool override;

private:
    auto addValue(const QString& name, ResultView view) -> ElidedLabel*;
    // The band's minimum SWR (at the end shown, with a feed system) and peak gain.
    void showExtrema(const std::optional<FeedEnds>& ends);

    QComboBox* frequency_{};
    SolveSelector* solve_{};
    QLabel* stale_{};
    QWidget* values_{};
    QLabel* resistanceName_{};
    QLabel* reactanceName_{};
    QLabel* swrName_{};
    ElidedLabel* resistance_{};
    ElidedLabel* reactance_{};
    ElidedLabel* swr_{};
    // The other end's SWR and the chain loss, small, beside the SWR; only with a feed system.
    ElidedLabel* swrOther_{};
    ElidedLabel* gain_{};
    ElidedLabel* frontToBack_{};
    ElidedLabel* frontToRear_{};
    ElidedLabel* extrema_{};
    // What setSummary showed, which setFeedEnds replaces and puts back.
    analysis::ResultSummary summary_;
    double referenceImpedanceOhms_{50.0};
    std::function<void(double)> frequencyChanged_;
    std::function<void(ResultView)> openView_;
};

}
