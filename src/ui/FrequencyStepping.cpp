#include "ui/FrequencyStepping.h"

#include <QComboBox>
#include <QKeyEvent>
#include <QLineEdit>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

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

// Largest 1-2-5 value at or below `value` (which must be positive).
auto oneTwoFiveAtMost(double value) -> double
{
    const auto decade = std::pow(10.0, std::floor(std::log10(value)));
    const auto mantissa = value / decade;
    if (mantissa >= 5.0 * (1.0 - Tolerance)) return 5.0 * decade;
    if (mantissa >= 2.0 * (1.0 - Tolerance)) return 2.0 * decade;
    return decade;
}

auto oneTwoFiveAbove(double value) -> double
{
    const auto decade = std::pow(10.0, std::floor(std::log10(value) + Tolerance));
    const auto mantissa = std::round(value / decade);
    return (mantissa >= 5.0 ? 10.0 : mantissa >= 2.0 ? 5.0 : 2.0) * decade;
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
    const auto next = direction > 0 ? oneTwoFiveAbove(oneTwoFiveAtMost(value * (1.0 + Tolerance)))
                                    : oneTwoFiveAtMost(value * (1.0 - Tolerance));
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
    auto next = value();
    for (int i = 0; i < std::abs(steps); ++i) next = rule_(next, steps > 0 ? 1 : -1);
    setValue(next);
    lineEdit()->selectAll();
}

}
