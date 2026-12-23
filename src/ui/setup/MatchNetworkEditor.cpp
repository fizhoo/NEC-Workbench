#include "ui/setup/MatchNetworkEditor.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace necwb::ui {
namespace {

using model::MatchKind;

constexpr auto FeetPerMeter = 1.0 / 0.3048;

struct KindInfo {
    MatchKind kind;
    const char* name;
    // The value as shown: its unit and the SI value of one unit.
    const char* unit;
    double scale;
    double defaultValue;
};

constexpr std::array Kinds{
    KindInfo{MatchKind::SeriesInductor, QT_TRANSLATE_NOOP("MatchNetworkEditor", "Series L"), " µH", 1e-6, 1e-6},
    KindInfo{MatchKind::ShuntInductor, QT_TRANSLATE_NOOP("MatchNetworkEditor", "Shunt L"), " µH", 1e-6, 1e-6},
    KindInfo{MatchKind::SeriesCapacitor, QT_TRANSLATE_NOOP("MatchNetworkEditor", "Series C"), " pF", 1e-12, 100e-12},
    KindInfo{MatchKind::ShuntCapacitor, QT_TRANSLATE_NOOP("MatchNetworkEditor", "Shunt C"), " pF", 1e-12, 100e-12},
    KindInfo{MatchKind::SeriesResistor, QT_TRANSLATE_NOOP("MatchNetworkEditor", "Series R"), " Ω", 1.0, 10.0},
    KindInfo{MatchKind::ShuntResistor, QT_TRANSLATE_NOOP("MatchNetworkEditor", "Shunt R"), " Ω", 1.0, 1000.0},
    KindInfo{MatchKind::Transformer, QT_TRANSLATE_NOOP("MatchNetworkEditor", "Transformer"), " : 1", 1.0, 4.0},
    KindInfo{MatchKind::SeriesLine, QT_TRANSLATE_NOOP("MatchNetworkEditor", "Series line"), "", 1.0, 0.0},
    KindInfo{MatchKind::OpenStub, QT_TRANSLATE_NOOP("MatchNetworkEditor", "Open stub"), "", 1.0, 0.0},
    KindInfo{MatchKind::ShortStub, QT_TRANSLATE_NOOP("MatchNetworkEditor", "Shorted stub"), "", 1.0, 0.0},
    KindInfo{MatchKind::Balun, QT_TRANSLATE_NOOP("MatchNetworkEditor", "Balun"), " : 1", 1.0, 4.0},
};

auto info(MatchKind kind) -> const KindInfo&
{
    return *std::ranges::find(Kinds, kind, &KindInfo::kind);
}

auto kindName(MatchKind kind) -> QString
{
    return QCoreApplication::translate("MatchNetworkEditor", info(kind).name);
}

auto lengthText(double meters, bool feet) -> QString
{
    return feet ? QObject::tr("%1 ft").arg(meters * FeetPerMeter, 0, 'g', 4)
                : QObject::tr("%1 m").arg(meters, 0, 'g', 4);
}

auto lengthText(const model::FeedLine& line) -> QString
{
    return lengthText(line.lengthMeters, line.lengthInFeet);
}

// At the same place: the same end, or the same distance along the line.
auto samePlace(const model::MatchElement& first, const model::MatchElement& second) -> bool
{
    return first.place == second.place
        && (first.place != model::MatchPlace::Along
            || first.distanceMeters == second.distanceMeters);
}

auto placeTip(const model::MatchElement& element) -> QString
{
    if (element.place == model::MatchPlace::Along) {
        return QObject::tr("At %1 from the antenna along the line")
            .arg(lengthText(element.distanceMeters, element.distanceInFeet));
    }
    return element.place == model::MatchPlace::Radio ? QObject::tr("At the radio end")
                                                     : QObject::tr("At the feedpoint end");
}

auto spin(QWidget* parent, const char* name, double minimum, double maximum, int decimals)
    -> QDoubleSpinBox*
{
    auto* box = new QDoubleSpinBox(parent);
    box->setObjectName(QString::fromLatin1(name));
    box->setRange(minimum, maximum);
    box->setDecimals(decimals);
    box->setKeyboardTracking(false);
    box->setMinimumWidth(80);
    return box;
}

auto toolButton(QWidget* parent, const char* name, const QString& text, const QString& tip)
    -> QToolButton*
{
    auto* button = new QToolButton(parent);
    button->setObjectName(QString::fromLatin1(name));
    button->setText(text);
    button->setToolTip(tip);
    button->setAutoRaise(true);
    return button;
}

}

auto matchElementText(const model::MatchElement& element) -> QString
{
    const auto& kind = info(element.kind);
    auto text = kindName(element.kind);
    if (model::isLineElement(element.kind))
        return text + QStringLiteral(" ") + lengthText(element.line) + QStringLiteral(" ")
            + QString::fromStdString(element.line.type);
    text += QStringLiteral(" %1%2").arg(element.value / kind.scale, 0, 'g', 5)
                .arg(QString::fromUtf8(kind.unit));
    if (element.q) text += QObject::tr(" · Q %1").arg(*element.q, 0, 'g', 5);
    return text;
}

MatchNetworkEditor::MatchNetworkEditor(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("matchNetwork"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);

    auto* buttons = new QHBoxLayout;
    buttons->setSpacing(0);
    auto* add = toolButton(this, "matchAdd", tr("+"), tr("Add a part after the selected one"));
    add->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu(add);
    for (const auto& kind : Kinds) {
        if (kind.kind == MatchKind::Balun) continue;
        auto* action = menu->addAction(kindName(kind.kind));
        action->setObjectName(QStringLiteral("matchAdd%1").arg(static_cast<int>(kind.kind)));
        connect(action, &QAction::triggered, this, [this, which = kind.kind] { this->add(which); });
    }
    add->setMenu(menu);
    remove_ = toolButton(this, "matchRemove", tr("−"), tr("Remove the selected part"));
    up_ = toolButton(this, "matchUp", tr("↑"), tr("Move toward the antenna"));
    down_ = toolButton(this, "matchDown", tr("↓"), tr("Move toward the radio"));
    for (auto* button : {add, remove_, up_, down_}) buttons->addWidget(button);
    buttons->addStretch();
    layout->addLayout(buttons);

    list_ = new QListWidget(this);
    list_->setObjectName(QStringLiteral("matchList"));
    list_->setToolTip(tr("From the antenna toward the radio: the feedpoint end's parts, then the "
                         "balun and line, then the radio end's. Numbers as on the Smith chart."));
    list_->setUniformItemSizes(true);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(list_);

    form_ = new QFormLayout;
    form_->setContentsMargins(0, 0, 0, 0);
    form_->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    place_ = new QComboBox(this);
    place_->setObjectName(QStringLiteral("matchPlace"));
    place_->addItem(tr("Feedpoint end"), static_cast<int>(model::MatchPlace::Feedpoint));
    place_->addItem(tr("Along line"), static_cast<int>(model::MatchPlace::Along));
    place_->addItem(tr("Radio end"), static_cast<int>(model::MatchPlace::Radio));
    place_->setToolTip(tr("Between the feedpoint and the line, at a distance along the line, or "
                          "between the line and the radio"));
    distance_ = spin(this, "matchDistance", 0.0, 100000.0, 3);
    distance_->setToolTip(tr("Distance from the antenna along the main line; a series line in "
                             "the match does not count"));
    distanceNote_ = new QLabel(this);
    distanceNote_->setObjectName(QStringLiteral("matchDistanceNote"));
    distanceNote_->setWordWrap(true);
    distanceRow_ = new QWidget(this);
    auto* distanceLayout = new QVBoxLayout(distanceRow_);
    distanceLayout->setContentsMargins(0, 0, 0, 0);
    distanceLayout->setSpacing(0);
    distanceLayout->addWidget(distance_);
    distanceLayout->addWidget(distanceNote_);
    value_ = spin(this, "matchValue", 0.0001, 1.0e7, 4);
    q_ = spin(this, "matchQ", 0.0, 100000.0, 0);
    q_->setSpecialValueText(tr("Ideal"));
    q_->setToolTip(tr("Unloaded Q, as a series loss resistance X/Q; Ideal for none"));
    line_ = new QComboBox(this);
    line_->setObjectName(QStringLiteral("matchLine"));
    for (const auto& preset : model::feedLinePresets()) {
        const auto name = QString::fromUtf8(preset.name.data(), static_cast<qsizetype>(preset.name.size()));
        line_->addItem(name, name);
    }
    line_->addItem(tr("Custom"), QString::fromLatin1(model::CustomLineType));
    length_ = spin(this, "matchLength", 0.0, 100000.0, 3);
    lineImpedance_ = spin(this, "matchLineZ0", 1.0, 2000.0, 2);
    lineImpedance_->setSuffix(tr(" Ω"));
    velocityFactor_ = spin(this, "matchLineVf", 0.01, 1.0, 3);
    velocityFactor_->setSingleStep(0.01);
    loss_ = spin(this, "matchLineLoss", 0.0, 1000.0, 4);
    loss_->setToolTip(tr("Matched loss, scaled as √f; 0 for a lossless line"));
    form_->addRow(tr("At"), place_);
    form_->addRow(tr("Distance"), distanceRow_);
    form_->addRow(tr("Value"), value_);
    form_->addRow(tr("Q"), q_);
    form_->addRow(tr("Line"), line_);
    form_->addRow(tr("Length"), length_);
    form_->addRow(tr("Z0"), lineImpedance_);
    form_->addRow(tr("VF"), velocityFactor_);
    form_->addRow(tr("Loss"), loss_);
    layout->addLayout(form_);

    connect(list_, &QListWidget::currentRowChanged, this, [this] { showSelected(); });
    connect(remove_, &QToolButton::clicked, this, [this] { remove(); });
    connect(up_, &QToolButton::clicked, this, [this] { move(-1); });
    connect(down_, &QToolButton::clicked, this, [this] { move(1); });
    connect(place_, &QComboBox::activated, this, [this] { placePicked(); });
    connect(line_, &QComboBox::activated, this, [this] { lineTypePicked(); });
    // Each field sets only its own value, so the others keep theirs unrounded.
    const auto field = [this](QDoubleSpinBox* box, auto apply) {
        connect(box, &QDoubleSpinBox::valueChanged, this, [this, apply](double value) {
            const auto row = selected();
            if (updating_ || row < 0) return;
            apply(elements_[static_cast<std::size_t>(row)], value);
            fieldsEdited();
        });
        connect(box, &QDoubleSpinBox::editingFinished, this, [this] { changed(true); });
    };
    field(distance_, [this](model::MatchElement& element, double value) {
        element.distanceMeters = feet_ ? value / FeetPerMeter : value;
        element.distanceInFeet = feet_;
    });
    field(value_, [](model::MatchElement& element, double value) {
        element.value = value * info(element.kind).scale;
    });
    field(q_, [](model::MatchElement& element, double value) {
        element.q = value > 0.0 ? std::optional{value} : std::nullopt;
    });
    field(length_, [this](model::MatchElement& element, double value) {
        element.line.lengthMeters = feet_ ? value / FeetPerMeter : value;
        element.line.lengthInFeet = feet_;
    });
    field(lineImpedance_, [](model::MatchElement& element, double value) {
        element.line.characteristicImpedanceOhms = value;
    });
    field(velocityFactor_, [](model::MatchElement& element, double value) {
        element.line.velocityFactor = value;
    });
    field(loss_, [](model::MatchElement& element, double value) {
        element.line.loss.dbPer100Feet = value;
    });
    showList();
}

void MatchNetworkEditor::setElements(std::vector<model::MatchElement> elements)
{
    // The same parts need no new list, but take their ids, which the Feed page goes by.
    const auto same = elements == elements_;
    elements_ = std::move(elements);
    if (!same) showList();
}

void MatchNetworkEditor::setFeet(bool feet)
{
    feet_ = feet;
    showSelected();
}

void MatchNetworkEditor::setLineLength(std::optional<double> meters)
{
    if (meters == lineLength_) return;
    lineLength_ = meters;
    showDistanceNote();
}

void MatchNetworkEditor::setChangedCallback(std::function<void(bool)> callback)
{
    changed_ = std::move(callback);
}

auto MatchNetworkEditor::selected() const -> int
{
    const auto row = list_->currentRow();
    return row >= 0 && row < static_cast<int>(elements_.size()) ? row : -1;
}

void MatchNetworkEditor::add(MatchKind kind)
{
    model::MatchElement element;
    element.kind = kind;
    element.value = info(kind).defaultValue;
    if (model::isLineElement(kind)) {
        element.line.lengthInFeet = feet_;
        element.line.lengthMeters = feet_ ? 3.0 / FeetPerMeter : 1.0;
    }
    // After the selected part, at its end; else last at the feedpoint end, next to the line.
    const auto row = selected();
    std::size_t at = 0;
    if (row >= 0) {
        element.place = elements_[static_cast<std::size_t>(row)].place;
        at = static_cast<std::size_t>(row) + 1;
    } else {
        while (at < elements_.size() && elements_[at].place == model::MatchPlace::Feedpoint) ++at;
    }
    elements_.insert(elements_.begin() + static_cast<std::ptrdiff_t>(at), element);
    showList();
    list_->setCurrentRow(static_cast<int>(at));
    changed(true);
}

void MatchNetworkEditor::remove()
{
    const auto row = selected();
    if (row < 0) return;
    elements_.erase(elements_.begin() + row);
    showList();
    list_->setCurrentRow(std::min(row, static_cast<int>(elements_.size()) - 1));
    changed(true);
}

void MatchNetworkEditor::move(int step)
{
    const auto row = selected();
    const auto other = row + step;
    if (row < 0 || other < 0 || other >= static_cast<int>(elements_.size())
        || !samePlace(elements_[static_cast<std::size_t>(other)],
            elements_[static_cast<std::size_t>(row)]))
        return;
    std::swap(elements_[static_cast<std::size_t>(row)], elements_[static_cast<std::size_t>(other)]);
    showList();
    list_->setCurrentRow(other);
    changed(true);
}

void MatchNetworkEditor::placePicked()
{
    const auto row = selected();
    if (row < 0) return;
    auto element = elements_[static_cast<std::size_t>(row)];
    const auto place = static_cast<model::MatchPlace>(place_->currentData().toInt());
    if (element.place == place) return;
    // It lands next to the line: last at the feedpoint end, first at the radio end, and along
    // the line at the distance it had, or at 0.
    element.place = place;
    elements_.erase(elements_.begin() + row);
    const auto after = place == model::MatchPlace::Feedpoint ? 0 : 1;
    const auto next = std::ranges::find_if(elements_, [after](const auto& other) {
        return model::placeRank(other.place) > after;
    });
    const auto at = elements_.insert(next, element);
    showList();
    list_->setCurrentRow(static_cast<int>(at - elements_.begin()));
    changed(true);
}

void MatchNetworkEditor::lineTypePicked()
{
    const auto row = selected();
    if (row < 0) return;
    auto& line = elements_[static_cast<std::size_t>(row)].line;
    const auto type = line_->currentData().toString().toStdString();
    // Custom starts from the preset it replaces, lossless.
    if (type == model::CustomLineType && line.type != type) {
        if (const auto* preset = model::findFeedLinePreset(line.type)) {
            line.characteristicImpedanceOhms = preset->characteristicImpedanceOhms;
            line.velocityFactor = preset->velocityFactor;
        }
        line.loss = {};
    }
    line.type = type;
    fieldsEdited();
    showSelected();
    changed(true);
}

void MatchNetworkEditor::fieldsEdited()
{
    const auto row = selected();
    if (row >= 0) {
        list_->item(row)->setText(QStringLiteral("%1 · %2").arg(row + 1)
            .arg(matchElementText(elements_[static_cast<std::size_t>(row)])));
        list_->item(row)->setToolTip(placeTip(elements_[static_cast<std::size_t>(row)]));
    }
    showDistanceNote();
    changed(false);
}

void MatchNetworkEditor::showList()
{
    const QSignalBlocker blocker(list_);
    const auto row = list_->currentRow();
    list_->clear();
    for (std::size_t index = 0; index < elements_.size(); ++index) {
        const auto& element = elements_[index];
        auto* item = new QListWidgetItem(QStringLiteral("%1 · %2").arg(index + 1)
            .arg(matchElementText(element)), list_);
        item->setToolTip(placeTip(element));
    }
    if (!elements_.empty())
        list_->setCurrentRow(std::clamp(row, 0, static_cast<int>(elements_.size()) - 1));
    // Room for four rows; it scrolls beyond.
    const auto rows = std::clamp(static_cast<int>(elements_.size()), 1, 4);
    list_->setFixedHeight(rows * list_->fontMetrics().height() * 3 / 2 + 2 * list_->frameWidth() + 2);
    list_->setVisible(!elements_.empty());
    showSelected();
}

void MatchNetworkEditor::showSelected()
{
    updating_ = true;
    const auto row = selected();
    const auto* element = row >= 0 ? &elements_[static_cast<std::size_t>(row)] : nullptr;
    const auto kind = element ? element->kind : MatchKind::SeriesInductor;
    const auto line = element && model::isLineElement(kind);
    const auto reactive = element && model::isReactiveElement(kind);
    const auto custom = line && element->line.type == model::CustomLineType;
    remove_->setEnabled(element != nullptr);
    up_->setEnabled(row > 0 && samePlace(elements_[static_cast<std::size_t>(row) - 1], *element));
    down_->setEnabled(element && row + 1 < static_cast<int>(elements_.size())
        && samePlace(elements_[static_cast<std::size_t>(row) + 1], *element));
    form_->setRowVisible(place_, element != nullptr);
    form_->setRowVisible(distanceRow_, element && element->place == model::MatchPlace::Along);
    form_->setRowVisible(value_, element && !line);
    form_->setRowVisible(q_, reactive);
    form_->setRowVisible(line_, line);
    form_->setRowVisible(length_, line);
    form_->setRowVisible(lineImpedance_, custom);
    form_->setRowVisible(velocityFactor_, custom);
    form_->setRowVisible(loss_, custom);
    if (element) {
        const QSignalBlocker blockers[]{QSignalBlocker(place_), QSignalBlocker(distance_),
            QSignalBlocker(value_),
            QSignalBlocker(q_), QSignalBlocker(line_), QSignalBlocker(length_),
            QSignalBlocker(lineImpedance_), QSignalBlocker(velocityFactor_), QSignalBlocker(loss_)};
        place_->setCurrentIndex(place_->findData(static_cast<int>(element->place)));
        distance_->setSuffix(feet_ ? tr(" ft") : tr(" m"));
        distance_->setValue(element->distanceMeters * (feet_ ? FeetPerMeter : 1.0));
        const auto& shown = info(kind);
        value_->setSuffix(QString::fromUtf8(shown.unit));
        value_->setDecimals(kind == MatchKind::SeriesCapacitor || kind == MatchKind::ShuntCapacitor
                ? 2 : kind == MatchKind::Transformer ? 3 : 4);
        value_->setValue(element->value / shown.scale);
        q_->setValue(element->q.value_or(0.0));
        line_->setCurrentIndex(std::max(0, line_->findData(QString::fromStdString(element->line.type))));
        length_->setSuffix(feet_ ? tr(" ft") : tr(" m"));
        length_->setValue(element->line.lengthMeters * (feet_ ? FeetPerMeter : 1.0));
        lineImpedance_->setValue(element->line.characteristicImpedanceOhms);
        velocityFactor_->setValue(element->line.velocityFactor);
        loss_->setSuffix(tr(" dB/100 ft @ %1 MHz").arg(element->line.loss.frequencyMHz, 0, 'g', 6));
        loss_->setValue(element->line.loss.dbPer100Feet);
    }
    updating_ = false;
    showDistanceNote();
}

void MatchNetworkEditor::showDistanceNote()
{
    const auto row = selected();
    if (row < 0 || elements_[static_cast<std::size_t>(row)].place != model::MatchPlace::Along) return;
    const auto& element = elements_[static_cast<std::size_t>(row)];
    const auto length = lineLength_.value_or(0.0);
    QString note;
    auto warning = false;
    if (!lineLength_) {
        note = tr("No line: worked out at the feedpoint end, after the feedpoint parts");
        warning = true;
    } else if (element.distanceMeters > length || (length <= 0.0 && element.distanceMeters > 0.0)) {
        note = tr("Past the line's end: worked out at %1").arg(lengthText(length, feet_));
        warning = true;
    } else {
        note = tr("%1 from the radio").arg(lengthText(length - element.distanceMeters, feet_));
    }
    distanceNote_->setText(note);
    distanceNote_->setStyleSheet(warning ? QStringLiteral("color: #c0392b;")
                                         : QStringLiteral("color: palette(mid);"));
}

void MatchNetworkEditor::changed(bool now)
{
    if (!updating_ && changed_) changed_(now);
}

}
