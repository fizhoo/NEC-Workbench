#pragma once

#include "analysis/AnalysisResult.h"

#include <QComboBox>

#include <functional>

namespace necwb::ui {

// Picks one of a run's solves when its deck solves the same frequencies again after changing
// the model (analysis/SolveGroups.h). Hidden for an ordinary run. The box shows "Solve 2/3";
// its list names what changed before each solve ("Solve 2 · after LD").
class SolveSelector final : public QComboBox {
    Q_OBJECT

public:
    explicit SolveSelector(QWidget* parent = nullptr);

    // Lists the run's solves and selects one, without calling back.
    void setSolves(const analysis::AnalysisResult& run, int selected);
    void setSolveChangedCallback(std::function<void(int)> callback);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    std::function<void(int)> solveChanged_;
};

}
