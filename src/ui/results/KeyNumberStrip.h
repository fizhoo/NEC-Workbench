#pragma once

#include "analysis/ResultSummary.h"
#include "ui/results/ResultState.h"

#include <QWidget>

#include <functional>
#include <vector>

class QComboBox;
class QLabel;

namespace necwb::ui {

class ElidedLabel;
class SolveSelector;

// The selected frequency and the numbers at it: R, X, SWR, gain with its direction, F/B and
// F/R (with the SWR at the radio when a feed chain is set), with the band's minimum SWR and peak gain on a second line. The frequency selector
// here is the only one, and so is the solve selector beside it; every result view follows them.
class KeyNumberStrip final : public QWidget {
public:
    explicit KeyNumberStrip(QWidget* parent = nullptr);

    void setFrequencies(const std::vector<double>& frequenciesMHz,
        std::optional<double> selectedMHz);
    void setSummary(const analysis::ResultSummary& summary, double referenceImpedanceOhms);
    // At the radio end of the feed chain, for the source it feeds.
    struct RadioValues {
        double swr{};
        std::optional<double> chainLossDb;
    };
    // Adds the SWR at the radio after the feedpoint's, after each setSummary; nothing without a
    // chain.
    void setRadio(const std::optional<RadioValues>& radio);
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

    QComboBox* frequency_{};
    SolveSelector* solve_{};
    QLabel* stale_{};
    QWidget* values_{};
    ElidedLabel* resistance_{};
    ElidedLabel* reactance_{};
    ElidedLabel* swr_{};
    ElidedLabel* gain_{};
    ElidedLabel* frontToBack_{};
    ElidedLabel* frontToRear_{};
    ElidedLabel* extrema_{};
    // The feedpoint's SWR text and tooltip, which the radio's is added to.
    QString swrText_;
    QString swrToolTip_;
    std::function<void(double)> frequencyChanged_;
    std::function<void(ResultView)> openView_;
};

}
