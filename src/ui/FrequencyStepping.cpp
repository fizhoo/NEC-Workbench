#include "ui/FrequencyStepping.h"

#include <QComboBox>
#include <QKeyEvent>
#include <QLineEdit>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <vector>

namespace necwb::ui {
namespace {

constexpr auto Tolerance = 1.0e-9;
constexpr auto WheelNotch = 120;

auto keyDirection(const QKeyEvent* event) -> int
{
    if ((event->modifiers() & ~Qt::KeypadModifier) != Qt::NoModifier) return 0;
    switch (event->key()) {
    case Qt::Key_Up:
    case Qt::Key_Right: return 1;
    case Qt::Key_Down:
    case Qt::Key_Left: return -1;
    default: return 0;
    }
}

// The 1-2-5 values from a decade below `value` to a decade above it, ascending.
auto oneTwoFiveAround(double value) -> std::vector<double>
{
    const auto exponent = static_cast<int>(std::floor(std::log10(value)));
    std::vector<double> values;
    for (int e = exponent - 1; e <= exponent + 1; ++e) {
        const auto decade = std::pow(10.0, e);
        for (const auto mantissa : {1.0, 2.0, 5.0}) values.push_back(mantissa * decade);
    }
    return values;
}

// Largest 1-2-5 value at or below `value` (which must be positive).
auto oneTwoFiveAtMost(double value) -> double
{
    auto result = 0.0;
    for (const auto candidate : oneTwoFiveAround(value))
        if (candidate <= value * (1.0 + Tolerance)) result = candidate;
    return result;
}

// Largest 1-2-5 value strictly below `value` (which must be positive).
auto oneTwoFiveBelow(double value) -> double
{
    auto result = 0.0;
    for (const auto candidate : oneTwoFiveAround(value))
        if (candidate < value * (1.0 - Tolerance)) result = candidate;
    return result;
}

// Smallest 1-2-5 value strictly above `value` (which must be positive).
auto oneTwoFiveAbove(double value) -> double
{
    for (const auto candidate : oneTwoFiveAround(value))
        if (candidate > value * (1.0 + Tolerance)) return candidate;
    return 10.0 * oneTwoFiveAtMost(value);
}

class FrequencyStepFilter final : public QObject {
public:
    explicit FrequencyStepFilter(QComboBox* picker) : QObject(picker), picker_(picker) {}

protected:
    auto eventFilter(QObject* watched, QEvent* event) -> bool override
    {
        if (watched != picker_) return false;
        switch (event->type()) {
        case QEvent::ShortcutOverride:
            if (keyDirection(static_cast<QKeyEvent*>(event)) != 0) {
                event->accept();
                return true;
            }
            return false;
        case QEvent::KeyPress:
            if (const auto direction = keyDirection(static_cast<QKeyEvent*>(event))) {
                step(direction);
                return true;
            }
            return false;
        case QEvent::Wheel: {
            const auto delta = static_cast<QWheelEvent*>(event)->angleDelta().y();
            if (delta == 0) return true;
            if ((delta > 0) != (wheel_ > 0)) wheel_ = 0;
            wheel_ += delta;
            while (std::abs(wheel_) >= WheelNotch) {
                const auto direction = wheel_ > 0 ? 1 : -1;
                step(direction);
                wheel_ -= direction * WheelNotch;
            }
            return true;
        }
        default: return false;
        }
    }

private:
    void step(int direction)
    {
        if (picker_->count() == 0) return;
        const auto current = picker_->currentIndex();
        const auto next = current < 0 ? 0 : std::clamp(current + direction, 0, picker_->count() - 1);
        if (next != current) picker_->setCurrentIndex(next);
    }

    QComboBox* picker_;
    int wheel_{};
};

}

void stepThroughFrequencies(QComboBox* picker)
{
    picker->installEventFilter(new FrequencyStepFilter(picker));
}

auto adjacentOneTwoFive(double value, int direction, double smallest) -> double
{
    if (value < smallest * (1.0 - Tolerance)) return smallest;
    const auto next = direction > 0 ? oneTwoFiveAbove(value) : oneTwoFiveBelow(value);
    return std::max(next, smallest);
}

auto oneTwoFiveStepFor(double value, double smallest) -> double
{
    if (value <= 0.0) return smallest;
    return std::max(oneTwoFiveAtMost(value * 0.01), smallest);
}

void RuleStepSpinBox::stepBy(int steps)
{
    if (!rule_) {
        QDoubleSpinBox::stepBy(steps);
        return;
    }
    // With keyboard tracking off, typed text is not yet the value: step from what was typed.
    interpretText();
    auto next = value();
    for (int i = 0; i < std::abs(steps); ++i) next = rule_(next, steps > 0 ? 1 : -1);
    setValue(next);
    lineEdit()->selectAll();
}

}
