#include "ui/setup/MatchNetworkEditor.h"

#include "ui/analysis/FeedPartStyle.h"

#include <QAction>
#include <QComboBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPixmap>
#include <QSignalBlocker>
#include <QToolButton>
#include <QScrollBar>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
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

auto lengthText(const model::FeedLine& line, std::optional<bool> inFeet) -> QString
{
    return lengthText(line.lengthMeters, inFeet.value_or(line.lengthInFeet));
}

auto placeTip(const model::MatchElement& element, bool feet) -> QString
{
    if (element.place == model::MatchPlace::Along) {
        return QObject::tr("At %1 from the antenna along the line")
            .arg(lengthText(element.distanceMeters, feet));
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

auto placeText(const model::MatchElement& element, bool feet) -> QString
{
    if (element.place == model::MatchPlace::Along)
        return QObject::tr("at %1").arg(lengthText(element.distanceMeters, feet));
    return element.place == model::MatchPlace::Radio ? QObject::tr("Radio") : QObject::tr("Feedpoint");
}

}

auto feedLengthStep(bool feet) -> double
{
    return feet ? 0.1 : 0.01;
}

auto matchElementText(const model::MatchElement& element, std::optional<bool> inFeet) -> QString
{
    const auto& kind = info(element.kind);
    auto text = kindName(element.kind);
    if (model::isLineElement(element.kind))
        return text + QStringLiteral(" ") + lengthText(element.line, inFeet) + QStringLiteral(" ")
            + QString::fromStdString(element.line.type);
    if (element.kind == MatchKind::Balun) {
        text += QStringLiteral(" %1:1").arg(element.value, 0, 'g', 6);
        if (element.lossDb > 0.0) text += QObject::tr(" · %1 dB").arg(element.lossDb, 0, 'g', 4);
        return text;
    }
    text += QStringLiteral(" %1%2").arg(element.value / kind.scale, 0, 'g', 5)
                .arg(QString::fromUtf8(kind.unit));
    if (element.q) text += QObject::tr(" · Q %1").arg(*element.q, 0, 'g', 5);
    return text;
}

auto matchElementValueText(const model::MatchElement& element) -> QString
{
    if (model::isLineElement(element.kind)) return lengthText(element.line, std::nullopt);
    if (element.kind == MatchKind::Balun || element.kind == MatchKind::Transformer)
        return QStringLiteral("%1:1").arg(element.value, 0, 'g', 6);
    const auto& kind = info(element.kind);
    return QStringLiteral("%1%2").arg(element.value / kind.scale, 0, 'g', 5)
        .arg(QString::fromUtf8(kind.unit));
}

auto matchElementPlaceText(const model::MatchElement& element, std::optional<bool> inFeet) -> QString
{
    if (element.place == model::MatchPlace::Along) {
        return QObject::tr("at %1").arg(
            lengthText(element.distanceMeters, inFeet.value_or(element.distanceInFeet)));
    }
    return element.place == model::MatchPlace::Radio ? QObject::tr("at the radio end")
                                                     : QObject::tr("at the feedpoint end");
}

MatchNetworkEditor::MatchNetworkEditor(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("matchNetwork"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);

    list_ = new QListWidget(this);
    list_->setObjectName(QStringLiteral("matchList"));
    list_->setToolTip(tr("The feed system from the antenna to the radio, in the order it is "
                         "worked out, labelled as on the Smith chart. The line's rows are its "
                         "slices between the parts along it: select one to edit the line."));
    list_->setUniformItemSizes(true);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setTextElideMode(Qt::ElideMiddle);
    layout->addWidget(list_);

    auto* buttons = new QHBoxLayout;
    buttons->setSpacing(0);
    auto* add = toolButton(this, "matchAdd", tr("+"),
        tr("Add a part after the selected one, at its place; with none selected, last at the "
           "feedpoint end"));
    add->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu(add);
    for (const auto& kind : Kinds) {
        auto* action = menu->addAction(kindName(kind.kind));
        action->setObjectName(QStringLiteral("matchAdd%1").arg(static_cast<int>(kind.kind)));
        connect(action, &QAction::triggered, this, [this, which = kind.kind] { this->add(which); });
        if (kind.kind == MatchKind::Balun) {
            addBalun_ = action;
            action->setToolTip(tr("A feed system has one balun"));
        }
    }
    add->setMenu(menu);
    remove_ = toolButton(this, "matchRemove", tr("−"), tr("Remove the selected part"));
    up_ = toolButton(this, "matchUp", tr("↑"),
        tr("Move toward the antenna (set At to place it anywhere along the line)"));
    down_ = toolButton(this, "matchDown", tr("↓"),
        tr("Move toward the radio (set At to place it anywhere along the line)"));
    for (auto* button : {add, remove_, up_, down_}) buttons->addWidget(button);
    buttons->addStretch();
    layout->addLayout(buttons);

    heading_ = new QLabel(this);
    heading_->setObjectName(QStringLiteral("matchHeading"));
    auto bold = heading_->font();
    bold.setBold(true);
    heading_->setFont(bold);
    layout->addWidget(heading_);
    problem_ = new QLabel(this);
    problem_->setObjectName(QStringLiteral("matchProblem"));
    problem_->setWordWrap(true);
    problem_->setStyleSheet(QStringLiteral("color: #c0392b;"));
    problem_->hide();
    layout->addWidget(problem_);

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
    distance_->setSingleStep(feedLengthStep(feet_));
    distance_->setToolTip(tr("Distance from the antenna along the main line; a series line in "
                             "the network does not count"));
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
    // A step a tenth of the value's size: 120 pF by 10 pF, 1.2 µH by 0.1 µH, 4:1 by 0.1, Q 200
    // by 10.
    for (auto* box : {value_, q_}) box->setStepType(QAbstractSpinBox::AdaptiveDecimalStepType);
    q_->setToolTip(tr("Unloaded Q, as a series loss resistance X/Q; Ideal for none"));
    balunLoss_ = spin(this, "matchBalunLoss", 0.0, 1000.0, 2);
    balunLoss_->setSuffix(tr(" dB"));
    balunLoss_->setSingleStep(0.1);
    balunLoss_->setToolTip(tr("A fixed loss, as a matched pad on the balun's radio side"));
    line_ = new QComboBox(this);
    line_->setObjectName(QStringLiteral("matchLine"));
    for (const auto& preset : model::feedLinePresets()) {
        const auto name = QString::fromUtf8(preset.name.data(), static_cast<qsizetype>(preset.name.size()));
        line_->addItem(name, name);
    }
    line_->addItem(tr("Custom"), QString::fromLatin1(model::CustomLineType));
    length_ = spin(this, "matchLength", 0.0, 100000.0, 3);
    length_->setSingleStep(feedLengthStep(feet_));
    lineImpedance_ = spin(this, "matchLineZ0", 1.0, 2000.0, 2);
    lineImpedance_->setSuffix(tr(" Ω"));
    lineImpedance_->setStepType(QAbstractSpinBox::AdaptiveDecimalStepType);
    velocityFactor_ = spin(this, "matchLineVf", 0.01, 1.0, 3);
    velocityFactor_->setSingleStep(0.01);
    loss_ = spin(this, "matchLineLoss", 0.0, 1000.0, 4);
    loss_->setToolTip(tr("Matched loss, scaled as √f; 0 for a lossless line"));
    loss_->setSingleStep(0.01);
    form_->addRow(tr("At"), place_);
    form_->addRow(tr("Distance"), distanceRow_);
    form_->addRow(tr("Value"), value_);
    form_->addRow(tr("Q"), q_);
    form_->addRow(tr("Loss"), balunLoss_);
    form_->addRow(tr("Line"), line_);
    form_->addRow(tr("Length"), length_);
    form_->addRow(tr("Z0"), lineImpedance_);
    form_->addRow(tr("VF"), velocityFactor_);
    form_->addRow(tr("Loss"), loss_);
    layout->addLayout(form_);

    connect(list_, &QListWidget::currentRowChanged, this, [this](int row) { rowPicked(row); });
    list_->installEventFilter(this);
    // Hover, for the Smith chart and its strip: the row under the pointer lights its path.
    list_->setMouseTracking(true);
    list_->viewport()->installEventFilter(this);
    connect(list_, &QListWidget::itemEntered, this, [this](QListWidgetItem* item) {
        const auto row = rowSelection(list_->row(item));
        if (row == hoveredRow_) return;
        hoveredRow_ = row;
        if (hovered_) hovered_(row);
    });
    connect(remove_, &QToolButton::clicked, this, [this] { remove(); });
    connect(up_, &QToolButton::clicked, this, [this] { move(-1); });
    connect(down_, &QToolButton::clicked, this, [this] { move(1); });
    connect(place_, &QComboBox::activated, this, [this] { placePicked(); });
    connect(line_, &QComboBox::activated, this, [this] { lineTypePicked(); });
    // Each field sets only its own value, so the others keep theirs exactly as written.
    const auto field = [this](QDoubleSpinBox* box, auto apply) {
        connect(box, &QDoubleSpinBox::valueChanged, this, [this, apply](double value) {
            const auto row = selected();
            if (updating_ || row < 0) return;
            apply(chain_.match[static_cast<std::size_t>(row)], value);
            fieldsEdited();
        });
        // A value typed and entered counts even when the box shows it already, as when it
        // shows the nearest it can hold to a value the deck gives that the part cannot have; a
        // click or Tab through it changes nothing.
        auto typed = std::make_shared<bool>(false);
        if (auto* text = box->findChild<QLineEdit*>()) {
            connect(text, &QLineEdit::textEdited, this, [typed] { *typed = true; });
        }
        connect(box, &QDoubleSpinBox::editingFinished, this, [this, box, apply, typed] {
            const auto row = selected();
            if (std::exchange(*typed, false) && !updating_ && row >= 0) {
                auto& element = chain_.match[static_cast<std::size_t>(row)];
                const auto before = element;
                apply(element, box->value());
                if (!(element == before)) fieldsEdited();
            }
            changed(true);
        });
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
    field(balunLoss_, [](model::MatchElement& element, double value) { element.lossDb = value; });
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
    showRows();
    showSelected();
}

void MatchNetworkEditor::setElements(std::vector<model::MatchElement> elements)
{
    // The same parts need no new fields, but take their ids, which the selection and the Smith
    // chart go by; the selection stays on its part. Other parts keep a selected part that is
    // still there, else the part listed where it was, when it is of the same kind.
    const auto same = elements == chain_.match;
    const auto previous = selection_;
    auto selection = selection_;
    if (selection.kind == model::FeedSelection::Kind::Part
        && std::ranges::find(elements, selection.id, &model::MatchElement::id) == elements.end()) {
        const auto index = model::partIndex(chain_, selection.id);
        selection = index && *index < elements.size()
                && elements[*index].kind == chain_.match[*index].kind
            ? model::FeedSelection::part(elements[*index].id) : model::FeedSelection{};
    }
    chain_.match = std::move(elements);
    selection_ = selection;
    showRows();
    if (!same) showSelected();
    if (selection != previous && selectionChanged_) selectionChanged_(selection_);
}

void MatchNetworkEditor::setFeet(bool feet)
{
    if (feet == feet_) return;
    feet_ = feet;
    showRows();
    showSelected();
}

void MatchNetworkEditor::setLine(std::optional<model::FeedLine> line)
{
    if (line == chain_.line) return;
    chain_.line = std::move(line);
    showRows();
    showDistanceNote();
}

void MatchNetworkEditor::setChangedCallback(std::function<void(bool)> callback)
{
    changed_ = std::move(callback);
}

void MatchNetworkEditor::setSelectionCallback(std::function<void(model::FeedSelection)> callback)
{
    selectionChanged_ = std::move(callback);
}

auto MatchNetworkEditor::eventFilter(QObject* watched, QEvent* event) -> bool
{
    if (watched == list_->viewport() && event->type() == QEvent::Leave
        && hoveredRow_.kind != model::FeedSelection::Kind::None) {
        hoveredRow_ = {};
        if (hovered_) hovered_({});
    }
    // Escape in the list clears the selection, here and on the Smith chart.
    if (watched == list_ && event->type() == QEvent::KeyPress
        && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape
        && selection_.kind != model::FeedSelection::Kind::None) {
        setSelection({}, true);
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void MatchNetworkEditor::setHighlighted(model::FeedSelection selection)
{
    if (selection == highlighted_) return;
    highlighted_ = selection;
    showHighlight();
}

void MatchNetworkEditor::setHoverCallback(std::function<void(model::FeedSelection)> callback)
{
    hovered_ = std::move(callback);
}

auto MatchNetworkEditor::rowSelection(int row) const -> model::FeedSelection
{
    if (row < 0 || row >= static_cast<int>(rows_.size())) return {};
    const auto& shown = rows_[static_cast<std::size_t>(row)];
    using Kind = analysis::NetworkRow::Kind;
    if (shown.kind == Kind::Slice) return model::FeedSelection::mainLine();
    if (shown.kind == Kind::Part && shown.index < chain_.match.size())
        return model::FeedSelection::part(chain_.match[shown.index].id);
    return {};
}

void MatchNetworkEditor::showHighlight()
{
    auto tint = list_->palette().color(QPalette::Highlight);
    tint.setAlpha(55);
    auto first = -1;
    for (auto row = 0; row < list_->count(); ++row) {
        const auto lit = highlighted_.kind != model::FeedSelection::Kind::None
            && rowSelection(row) == highlighted_;
        list_->item(row)->setBackground(lit ? QBrush(tint) : QBrush());
        list_->item(row)->setData(Qt::UserRole + 2, lit);
        if (lit && first < 0) first = row;
    }
    if (first >= 0) list_->scrollToItem(list_->item(first));
}

void MatchNetworkEditor::select(model::FeedSelection selection)
{
    setSelection(selection, false);
}

void MatchNetworkEditor::setSelection(model::FeedSelection selection, bool notify)
{
    if (selection.kind == model::FeedSelection::Kind::Part && !model::partIndex(chain_, selection.id))
        selection = {};
    if (selection.kind == model::FeedSelection::Kind::MainLine && !chain_.line) selection = {};
    const auto changed = selection != selection_;
    selection_ = selection;
    showRows();
    if (changed) showSelected();
    if (changed && notify && selectionChanged_) selectionChanged_(selection_);
}

auto MatchNetworkEditor::selected() const -> int
{
    if (selection_.kind != model::FeedSelection::Kind::Part) return -1;
    const auto index = model::partIndex(chain_, selection_.id);
    return index ? static_cast<int>(*index) : -1;
}

void MatchNetworkEditor::rowPicked(int row)
{
    if (updating_ || row < 0 || row >= static_cast<int>(rows_.size())) return;
    const auto& picked = rows_[static_cast<std::size_t>(row)];
    if (picked.kind == analysis::NetworkRow::Kind::Part)
        setSelection(model::FeedSelection::part(chain_.match[picked.index].id), true);
    else if (picked.kind == analysis::NetworkRow::Kind::Slice)
        setSelection(model::FeedSelection::mainLine(), true);
}

void MatchNetworkEditor::add(MatchKind kind)
{
    if (kind == MatchKind::Balun && !model::canAddBalun(chain_)) return;
    model::MatchElement element;
    element.kind = kind;
    element.value = info(kind).defaultValue;
    if (model::isLineElement(kind)) {
        element.line.lengthInFeet = feet_;
        element.line.lengthMeters = feet_ ? 3.0 / FeetPerMeter : 1.0;
    }
    const auto after = selection_.kind == model::FeedSelection::Kind::Part
        ? std::optional{selection_.id} : std::nullopt;
    const auto id = element.id;
    model::insertPart(chain_, after, std::move(element));
    setSelection(model::FeedSelection::part(id), true);
    changed(true);
}

void MatchNetworkEditor::remove()
{
    if (selected() < 0) return;
    // The part next to it toward the radio takes the selection, else the one before it.
    const auto order = model::electricalOrder(chain_);
    const auto at = std::ranges::find(order, static_cast<std::size_t>(selected())) - order.begin();
    std::optional<std::uint64_t> next;
    if (at + 1 < static_cast<std::ptrdiff_t>(order.size())) next = chain_.match[order[static_cast<std::size_t>(at + 1)]].id;
    else if (at > 0) next = chain_.match[order[static_cast<std::size_t>(at - 1)]].id;
    model::removePart(chain_, selection_.id);
    setSelection(next ? model::FeedSelection::part(*next) : model::FeedSelection{}, true);
    changed(true);
}

void MatchNetworkEditor::move(int step)
{
    if (selected() < 0 || !model::stepPart(chain_, selection_.id, step)) return;
    showRows();
    // Its place and At follow it to another place.
    showSelected();
    changed(true);
}

void MatchNetworkEditor::placePicked()
{
    if (selected() < 0) return;
    const auto place = static_cast<model::MatchPlace>(place_->currentData().toInt());
    if (!model::setPartPlace(chain_, selection_.id, place)) return;
    showRows();
    showSelected();
    changed(true);
}

void MatchNetworkEditor::lineTypePicked()
{
    const auto row = selected();
    if (row < 0) return;
    auto& line = chain_.match[static_cast<std::size_t>(row)].line;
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
    // A distance may move the part among the others; its fields stay as they are.
    showRows();
    showDistanceNote();
    changed(false);
}

auto MatchNetworkEditor::rowText(const analysis::NetworkRow& row) const -> QString
{
    switch (row.kind) {
    case analysis::NetworkRow::Kind::Antenna: return tr("ANTENNA");
    case analysis::NetworkRow::Kind::Radio: return tr("RADIO");
    case analysis::NetworkRow::Kind::Slice: {
        const auto type = chain_.line ? QString::fromStdString(chain_.line->type) : QString{};
        const auto unit = feet_ ? FeetPerMeter : 1.0;
        return QStringLiteral("      ┃ %1 %2 · %3–%4")
            .arg(type, lengthText(row.toMeters - row.fromMeters, feet_))
            .arg(row.fromMeters * unit, 0, 'g', 4)
            .arg(lengthText(row.toMeters, feet_));
    }
    case analysis::NetworkRow::Kind::Part: break;
    }
    const auto& element = chain_.match[row.index];
    return QStringLiteral("%1  %2 · %3%4")
        .arg(QString::fromStdString(row.label).leftJustified(4), matchElementText(element, feet_),
            placeText(element, feet_), row.warning.empty() ? QString{} : QStringLiteral(" ⚠"));
}

void MatchNetworkEditor::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange && list_ && !updating_) showRows();
}

void MatchNetworkEditor::showRows()
{
    // Every length on the page in the app's unit; the parts keep the unit each is written in.
    rows_ = analysis::networkRows(chain_, feet_);
    updating_ = true;
    const QSignalBlocker blocker(list_);
    const auto scroll = list_->verticalScrollBar() ? list_->verticalScrollBar()->value() : 0;
    list_->clear();
    auto current = -1;
    const auto warningColor = QColor(0xc0, 0x39, 0x2b);
    // Each row's family swatch, as the Smith chart and the network strip colour it; the ends get
    // a blank one so every row's text starts in the same place.
    const auto swatchSize = list_->fontMetrics().height() - 4;
    list_->setIconSize(QSize(swatchSize, swatchSize));
    QPixmap blank(swatchSize, swatchSize);
    blank.fill(Qt::transparent);
    for (std::size_t index = 0; index < rows_.size(); ++index) {
        const auto& row = rows_[index];
        auto* item = new QListWidgetItem(rowText(row), list_);
        using Kind = analysis::NetworkRow::Kind;
        item->setIcon(row.kind == Kind::Part
                ? familySwatch(partFamily(chain_.match[row.index].kind), list_->palette(), swatchSize)
                : row.kind == Kind::Slice
                ? familySwatch(PartFamily::MainLine, list_->palette(), swatchSize)
                : QIcon(blank));
        item->setData(Qt::UserRole + 1, row.kind == Kind::Part
                ? QVariant(static_cast<int>(partFamily(chain_.match[row.index].kind)))
                : row.kind == Kind::Slice ? QVariant(static_cast<int>(PartFamily::MainLine))
                                          : QVariant{});
        if (row.kind == Kind::Antenna || row.kind == Kind::Radio) {
            auto bold = item->font();
            bold.setBold(true);
            item->setFont(bold);
            item->setFlags(Qt::NoItemFlags);
            item->setToolTip(row.kind == Kind::Antenna ? tr("The antenna's feedpoint")
                                                       : tr("The radio, at the end of the feed system"));
        } else if (row.kind == Kind::Slice) {
            item->setForeground(list_->palette().color(QPalette::Disabled, QPalette::Text));
            item->setToolTip(tr("A slice of the main line, between the parts along it: select it "
                                "to edit the line, which is set once at the top"));
            if (selection_.kind == model::FeedSelection::Kind::MainLine && current < 0)
                current = static_cast<int>(index);
        } else {
            const auto& element = chain_.match[row.index];
            item->setToolTip(row.warning.empty() ? placeTip(element, feet_) : QString::fromStdString(row.warning));
            if (!row.warning.empty()) item->setForeground(warningColor);
            if (selection_.kind == model::FeedSelection::Kind::Part && element.id == selection_.id)
                current = static_cast<int>(index);
        }
        item->setData(Qt::UserRole, static_cast<int>(row.kind));
    }
    // The main line selected shows every slice selected.
    list_->setSelectionMode(selection_.kind == model::FeedSelection::Kind::MainLine
            ? QAbstractItemView::MultiSelection : QAbstractItemView::SingleSelection);
    if (current >= 0) list_->setCurrentRow(current);
    else list_->setCurrentRow(-1);
    if (selection_.kind == model::FeedSelection::Kind::MainLine) {
        for (std::size_t index = 0; index < rows_.size(); ++index) {
            if (rows_[index].kind == analysis::NetworkRow::Kind::Slice)
                list_->item(static_cast<int>(index))->setSelected(true);
        }
    }
    // Room for nine rows; it scrolls beyond.
    const auto shown = std::clamp(static_cast<int>(rows_.size()), 2, 9);
    const auto rowHeight = std::max(list_->sizeHintForRow(0), list_->fontMetrics().height() + 2);
    list_->setFixedHeight(shown * rowHeight + 2 * list_->frameWidth());
    if (list_->verticalScrollBar()) list_->verticalScrollBar()->setValue(scroll);
    if (current >= 0) list_->scrollToItem(list_->item(current));
    showHighlight();
    updating_ = false;
    showButtons();
}

void MatchNetworkEditor::showButtons()
{
    const auto part = selected() >= 0;
    remove_->setEnabled(part);
    up_->setEnabled(part && model::canStepPart(chain_, selection_.id, -1));
    down_->setEnabled(part && model::canStepPart(chain_, selection_.id, 1));
    addBalun_->setEnabled(model::canAddBalun(chain_));
}

void MatchNetworkEditor::showSelected()
{
    updating_ = true;
    const auto row = selected();
    const auto* element = row >= 0 ? &chain_.match[static_cast<std::size_t>(row)] : nullptr;
    const auto kind = element ? element->kind : MatchKind::SeriesInductor;
    const auto line = element && model::isLineElement(kind);
    const auto reactive = element && model::isReactiveElement(kind);
    const auto balun = element && kind == MatchKind::Balun;
    const auto custom = line && element->line.type == model::CustomLineType;
    if (element) {
        const auto labels = model::partLabels(chain_);
        heading_->setText(tr("%1  %2").arg(QString::fromStdString(labels[static_cast<std::size_t>(row)]),
            kindName(kind)));
    }
    heading_->setVisible(element != nullptr);
    // A value the deck gives that the part cannot have: the box shows the nearest it can hold,
    // and the part keeps the deck's until a box is changed.
    const auto problem = element ? model::partProblem(*element) : std::nullopt;
    problem_->setText(problem ? tr("%1: %2, so the feed system cannot be worked out. The deck's "
                                   "value is kept until you change it here.")
                                    .arg(kindName(kind), QString::fromStdString(*problem))
                              : QString{});
    problem_->setVisible(problem.has_value());
    form_->setRowVisible(place_, element != nullptr);
    form_->setRowVisible(distanceRow_, element && element->place == model::MatchPlace::Along);
    form_->setRowVisible(value_, element && !line);
    form_->setRowVisible(q_, reactive);
    form_->setRowVisible(balunLoss_, balun);
    form_->setRowVisible(line_, line);
    form_->setRowVisible(length_, line);
    form_->setRowVisible(lineImpedance_, custom);
    form_->setRowVisible(velocityFactor_, custom);
    form_->setRowVisible(loss_, custom);
    if (element) {
        const QSignalBlocker blockers[]{QSignalBlocker(place_), QSignalBlocker(distance_),
            QSignalBlocker(value_), QSignalBlocker(q_), QSignalBlocker(balunLoss_),
            QSignalBlocker(line_), QSignalBlocker(length_), QSignalBlocker(lineImpedance_),
            QSignalBlocker(velocityFactor_), QSignalBlocker(loss_)};
        place_->setCurrentIndex(place_->findData(static_cast<int>(element->place)));
        distance_->setSuffix(feet_ ? tr(" ft") : tr(" m"));
        distance_->setSingleStep(feedLengthStep(feet_));
        distance_->setValue(element->distanceMeters * (feet_ ? FeetPerMeter : 1.0));
        const auto& shown = info(kind);
        value_->setSuffix(QString::fromUtf8(shown.unit));
        value_->setToolTip(balun || kind == MatchKind::Transformer
                ? tr("Impedance ratio, antenna side : radio side: 4:1 turns 200 Ω at the "
                     "antenna into 50 Ω at the radio")
                : QString{});
        // The least value the box can hold at its decimals, above 0: a box rounds its minimum
        // to its decimals, and 0.0001 at 2 or 3 decimals would let it reach 0.
        const auto capacitor = kind == MatchKind::SeriesCapacitor || kind == MatchKind::ShuntCapacitor;
        const auto ratio = kind == MatchKind::Transformer || balun;
        value_->setDecimals(capacitor ? 2 : ratio ? 3 : 4);
        value_->setMinimum(capacitor || ratio ? 0.01 : 0.0001);
        value_->setValue(element->value / shown.scale);
        q_->setValue(element->q.value_or(0.0));
        balunLoss_->setValue(element->lossDb);
        line_->setCurrentIndex(std::max(0, line_->findData(QString::fromStdString(element->line.type))));
        length_->setSuffix(feet_ ? tr(" ft") : tr(" m"));
        length_->setSingleStep(feedLengthStep(feet_));
        length_->setValue(element->line.lengthMeters * (feet_ ? FeetPerMeter : 1.0));
        lineImpedance_->setValue(element->line.characteristicImpedanceOhms);
        velocityFactor_->setValue(element->line.velocityFactor);
        loss_->setSuffix(tr(" dB/100 ft @ %1 MHz").arg(element->line.loss.frequencyMHz, 0, 'g', 6));
        loss_->setValue(element->line.loss.dbPer100Feet);
    }
    updating_ = false;
    showButtons();
    showDistanceNote();
}

void MatchNetworkEditor::showDistanceNote()
{
    const auto row = selected();
    if (row < 0 || chain_.match[static_cast<std::size_t>(row)].place != model::MatchPlace::Along) return;
    const auto& element = chain_.match[static_cast<std::size_t>(row)];
    // The warning Model Check gives, else how far the part is from the radio.
    const auto found = std::ranges::find(rows_, static_cast<std::size_t>(row), [](const auto& shown) {
        return shown.kind == analysis::NetworkRow::Kind::Part ? shown.index : std::size_t(-1);
    });
    const auto warning = found != rows_.end() && !found->warning.empty();
    const auto note = warning ? QString::fromStdString(found->warning)
        : tr("%1 from the radio").arg(lengthText(model::lineLength(chain_) - element.distanceMeters, feet_));
    distanceNote_->setText(note);
    distanceNote_->setStyleSheet(warning ? QStringLiteral("color: #c0392b;")
                                         : QStringLiteral("color: palette(mid);"));
}

void MatchNetworkEditor::changed(bool now)
{
    if (!updating_ && changed_) changed_(now);
}

}
