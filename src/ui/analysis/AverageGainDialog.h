#pragma once

#include "analysis/AverageGainTest.h"

#include <QDialog>

class QComboBox;
class QDoubleSpinBox;

namespace necwb::ui {

// Asks for the Average Gain Test's frequency and environment before it runs.
class AverageGainDialog final : public QDialog {
public:
    // Over ground the test starts on the perfect-ground hemisphere.
    AverageGainDialog(double frequencyMHz, bool overGround, QWidget* parent = nullptr);

    [[nodiscard]] auto frequencyMHz() const -> double;
    [[nodiscard]] auto environment() const -> analysis::AverageGainEnvironment;

private:
    QDoubleSpinBox* frequency_{};
    QComboBox* environment_{};
};

}
