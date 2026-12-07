#include "ui/results/SolveSelector.h"

#include "analysis/SolveGroups.h"

#include <QSignalBlocker>

#include <algorithm>
#include <QStyleOptionComboBox>
#include <QStylePainter>

namespace necwb::ui {

SolveSelector::SolveSelector(QWidget* parent) : QComboBox(parent)
{
    setObjectName(QStringLiteral("resultsSolve"));
    setToolTip(tr("This deck solves again after changing the model (LD, EX, ...). Every result "
        "view shows the chosen solve; the last one is the model as the deck ends."));
    // Sized for "Solve 9/9", not for the longest entry in the list.
    setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    setMinimumContentsLength(9);
    hide();
    connect(this, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index >= 0 && solveChanged_) solveChanged_(index);
    });
}

void SolveSelector::setSolves(const analysis::AnalysisResult& run, int selected)
{
    const QSignalBlocker blocker(this);
    clear();
    const auto count = analysis::solveCount(run);
    for (auto solve = 0; solve < count; ++solve) {
        const auto change = QString::fromStdString(analysis::solveChangeText(run, solve));
        addItem(change.isEmpty() ? tr("Solve %1").arg(solve + 1)
                                 : tr("Solve %1 · %2").arg(solve + 1).arg(change));
    }
    setCurrentIndex(std::clamp(selected, 0, std::max(0, count - 1)));
    setVisible(count > 1);
}

void SolveSelector::setSolveChangedCallback(std::function<void(int)> callback)
{
    solveChanged_ = std::move(callback);
}

void SolveSelector::paintEvent(QPaintEvent* /*event*/)
{
    QStylePainter painter(this);
    QStyleOptionComboBox option;
    initStyleOption(&option);
    option.currentText = tr("Solve %1/%2").arg(currentIndex() + 1).arg(count());
    painter.drawComplexControl(QStyle::CC_ComboBox, option);
    painter.drawControl(QStyle::CE_ComboBoxLabel, option);
}

}
