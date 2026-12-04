#pragma once

#include <QDoubleSpinBox>

#include <functional>

class QComboBox;

namespace necwb::ui {

// A picker of solved frequencies, listed low to high: Up, Right and wheel-up select the
// next higher frequency, Down, Left and wheel-down the next lower, stopping at the ends.
// While the picker has focus it keeps the arrow keys from view-level shortcuts.
void stepThroughFrequencies(QComboBox* picker);

// The 1-2-5 value next to `value` in `direction` (+1 or -1), never below `smallest`.
[[nodiscard]] auto adjacentOneTwoFive(double value, int direction, double smallest) -> double;
// The largest 1-2-5 value at most 1% of `value`, never below `smallest`.
[[nodiscard]] auto oneTwoFiveStepFor(double value, double smallest) -> double;

// A spin box whose arrows, Page keys and wheel move by a rule rather than a fixed step.
// The rule takes the value and a direction (+1 or -1) and returns the next value.
class RuleStepSpinBox final : public QDoubleSpinBox {
public:
    using Rule = std::function<double(double value, int direction)>;
    using QDoubleSpinBox::QDoubleSpinBox;
    void setStepRule(Rule rule) { rule_ = std::move(rule); }
    void stepBy(int steps) override;

private:
    Rule rule_;
};

}
