#include "ui/analysis/AverageGainDialog.h"

#include "ui/DisplayFormat.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace necwb::ui {

AverageGainDialog::AverageGainDialog(double frequencyMHz, bool overGround, QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Average Gain Test"));
    auto* layout = new QVBoxLayout(this);
    auto* explanation = new QLabel(tr(
        "The solver runs a temporary lossless copy of this model at one frequency. Wire, ground, "
        "load, network, and transmission-line losses are removed; the authored NEC source is unchanged."),
        this);
    explanation->setWordWrap(true);
    layout->addWidget(explanation);
    auto* form = new QFormLayout;
    frequency_ = new QDoubleSpinBox(this);
    frequency_->setDecimals(DisplayDecimalPlaces);
    frequency_->setRange(0.000001, 1.0e9);
    frequency_->setSuffix(tr(" MHz"));
    frequency_->setValue(frequencyMHz);
    environment_ = new QComboBox(this);
    environment_->addItem(tr("Free space — full sphere, expected AGT 1.0"),
        static_cast<int>(analysis::AverageGainEnvironment::FreeSpace));
    environment_->addItem(tr("Perfect ground — hemisphere, expected AGT 2.0"),
        static_cast<int>(analysis::AverageGainEnvironment::PerfectGround));
    if (overGround) environment_->setCurrentIndex(1);
    form->addRow(tr("Frequency:"), frequency_);
    form->addRow(tr("Environment:"), environment_);
    layout->addLayout(form);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Run AGT"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

auto AverageGainDialog::frequencyMHz() const -> double
{
    return frequency_->value();
}

auto AverageGainDialog::environment() const -> analysis::AverageGainEnvironment
{
    return static_cast<analysis::AverageGainEnvironment>(environment_->currentData().toInt());
}

}
