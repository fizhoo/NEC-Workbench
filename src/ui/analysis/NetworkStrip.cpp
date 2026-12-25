#include "ui/analysis/NetworkStrip.h"

#include "analysis/FeedChain.h"
#include "ui/analysis/FeedPartStyle.h"
#include "ui/setup/MatchNetworkEditor.h"

#include <QAbstractButton>
#include <QEvent>
#include <QPainter>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QWheelEvent>

#include <algorithm>

namespace necwb::ui {

namespace {

constexpr auto FeetPerMeter = 1.0 / 0.3048;

auto lengthText(double meters, bool feet) -> QString
{
    return feet ? QObject::tr("%1 ft").arg(meters * FeetPerMeter, 0, 'g', 4)
                : QObject::tr("%1 m").arg(meters, 0, 'g', 4);
}

// A part's chip: its swatch and its text, sized for them alone (bold, so selecting it never moves
// the line), framed in the text colour when it is the selection, lit under the pointer and
// marked when it has the focus.
class Chip final : public QAbstractButton {
public:
    explicit Chip(QWidget* parent)
        : QAbstractButton(parent)
    {
        setCheckable(true);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_Hover);
    }

    [[nodiscard]] auto sizeHint() const -> QSize override
    {
        auto bold = font();
        bold.setBold(true);
        const QFontMetrics metrics(bold);
        return {Padding + iconSize().width() + Gap + metrics.horizontalAdvance(text()) + Padding,
            std::max(metrics.height(), iconSize().height()) + 4};
    }
    [[nodiscard]] auto minimumSizeHint() const -> QSize override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF box = QRectF(rect()).adjusted(0.75, 0.75, -0.75, -0.75);
        // Lit under the pointer, or where the chart or the Feed page points at it.
        const auto lit = underMouse() || property("lit").toBool();
        if (isChecked() || lit) {
            auto fill = palette().color(QPalette::Highlight);
            fill.setAlpha(isChecked() ? 45 : 40);
            painter.setPen(isChecked() ? QPen(palette().color(QPalette::Text), 1.5) : Qt::NoPen);
            painter.setBrush(fill);
            painter.drawRoundedRect(box, 3, 3);
        }
        if (hasFocus()) {
            painter.setPen(QPen(palette().color(QPalette::Highlight), 1.0, Qt::DotLine));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(box.adjusted(1.5, 1.5, -1.5, -1.5), 2, 2);
        }
        const auto swatch = iconSize();
        icon().paint(&painter, QRect(QPoint(Padding, (height() - swatch.height()) / 2), swatch));
        painter.setPen(palette().color(QPalette::Text));
        painter.setFont(font());
        painter.drawText(QRect(Padding + swatch.width() + Gap, 0, width(), height()),
            Qt::AlignLeft | Qt::AlignVCenter, text());
    }

private:
    static constexpr auto Padding = 4;
    static constexpr auto Gap = 4;
};

auto key(const model::FeedSelection& selection) -> QString
{
    return QStringLiteral("%1:%2").arg(static_cast<int>(selection.kind)).arg(selection.id);
}

}

NetworkStrip::NetworkStrip(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("smithNetworkStrip"));
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    const auto arrowButton = [this](const char* name, const QString& text, const QString& tip) {
        auto* button = new QToolButton(this);
        button->setObjectName(QString::fromLatin1(name));
        button->setText(text);
        button->setToolTip(tip);
        button->setAutoRaise(true);
        button->setFocusPolicy(Qt::NoFocus);
        button->setAutoRepeat(true);
        return button;
    };
    left_ = arrowButton("smithNetworkLeft", QStringLiteral("‹"), tr("Toward the antenna"));
    right_ = arrowButton("smithNetworkRight", QStringLiteral("›"), tr("Toward the radio"));
    scroll_ = new QScrollArea(this);
    scroll_->setObjectName(QStringLiteral("smithNetworkScroll"));
    scroll_->setFrameShape(QFrame::NoFrame);
    // One line, always: no scroll bar to make it two; the wheel, ‹ › and the keys scroll it.
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // The content at its own width, left-aligned, never spread to fill the strip.
    scroll_->setWidgetResizable(false);
    scroll_->viewport()->installEventFilter(this);
    content_ = new QWidget(scroll_);
    content_->setObjectName(QStringLiteral("smithNetworkContent"));
    row_ = new QHBoxLayout(content_);
    row_->setContentsMargins(2, 0, 2, 0);
    row_->setSpacing(4);
    scroll_->setWidget(content_);
    // The content keeps its own width (widgetResizable off), so it follows its layout itself:
    // every change of an item (shown, hidden, bold, new text) sizes it again.
    content_->installEventFilter(this);
    layout->addWidget(left_);
    layout->addWidget(scroll_, 1);
    layout->addWidget(right_);
    const auto scrollBy = [this](int direction) {
        auto* bar = scroll_->horizontalScrollBar();
        bar->setValue(bar->value() + direction * std::max(24, scroll_->viewport()->width() / 3));
    };
    connect(left_, &QToolButton::clicked, this, [scrollBy] { scrollBy(-1); });
    connect(right_, &QToolButton::clicked, this, [scrollBy] { scrollBy(1); });
    connect(scroll_->horizontalScrollBar(), &QScrollBar::rangeChanged, this,
        [this] { showScrollButtons(); });
    connect(scroll_->horizontalScrollBar(), &QScrollBar::valueChanged, this,
        [this] { showScrollButtons(); });
    rebuild();
}

void NetworkStrip::setChain(const std::optional<model::FeedChain>& chain)
{
    chain_ = chain;
    rebuild();
}

void NetworkStrip::setSelection(model::FeedSelection selection)
{
    if (selection == selection_) return;
    selection_ = selection;
    showChecks();
}

void NetworkStrip::setHighlighted(model::FeedSelection selection)
{
    if (selection == highlighted_) return;
    highlighted_ = selection;
    showHighlight();
}

void NetworkStrip::showHighlight()
{
    for (const auto& item : items_) {
        const auto lit = highlighted_.kind != model::FeedSelection::Kind::None
            && item.selection == highlighted_;
        if (item.widget->property("lit").toBool() == lit) continue;
        item.widget->setProperty("lit", lit);
        // A slice lit shows in the text colour; a chip draws its own.
        if (item.selection.kind == model::FeedSelection::Kind::MainLine && item.selection != selection_)
            item.widget->setForegroundRole(lit ? QPalette::Text : QPalette::PlaceholderText);
        item.widget->update();
    }
    // The lit chip in view, as the selected one is.
    for (const auto& item : items_) {
        if (item.widget->property("lit").toBool()) {
            scroll_->ensureWidgetVisible(item.widget, 16, 0);
            break;
        }
    }
}

void NetworkStrip::setSelectedCallback(std::function<void(model::FeedSelection)> callback)
{
    selected_ = std::move(callback);
}

void NetworkStrip::setHoveredCallback(std::function<void(model::FeedSelection)> callback)
{
    hovered_ = std::move(callback);
}

auto NetworkStrip::text() const -> QString
{
    QStringList parts;
    for (const auto& item : items_) parts.push_back(item.text);
    return parts.join(QStringLiteral(" → "));
}

void NetworkStrip::rebuild()
{
    // What each item says, and which part it is.
    struct Entry {
        QString text;
        QString tip;
        model::FeedSelection selection;
        std::optional<PartFamily> family;
        bool end{};
    };
    std::vector<Entry> entries;
    const auto& chain = chain_;
    if (chain && (chain->line || !chain->match.empty())) {
        const auto lineFeet = chain->line && chain->line->lengthInFeet;
        const auto lineName = chain->line && chain->line->type != model::CustomLineType
            ? QString::fromStdString(chain->line->type) : tr("the main line");
        for (const auto& row : analysis::networkRows(*chain)) {
            using Kind = analysis::NetworkRow::Kind;
            switch (row.kind) {
            case Kind::Antenna:
                entries.push_back({tr("ANT"), tr("The antenna's feedpoint"), {}, {}, true});
                break;
            case Kind::Radio:
                entries.push_back({tr("RADIO"), tr("The radio, at the end of the feed system"), {},
                    {}, true});
                break;
            case Kind::Slice:
                entries.push_back({lengthText(row.toMeters - row.fromMeters, lineFeet),
                    tr("%1, %2 to %3 from the antenna: select it for the main line")
                        .arg(lineName, lengthText(row.fromMeters, lineFeet),
                            lengthText(row.toMeters, lineFeet)),
                    model::FeedSelection::mainLine(), PartFamily::MainLine});
                break;
            case Kind::Part: {
                const auto& element = chain->match[row.index];
                const auto label = QString::fromStdString(row.label);
                auto tip = tr("%1, %2, %3").arg(label, matchElementText(element),
                    matchElementPlaceText(element));
                if (!row.warning.empty()) tip += QStringLiteral("\n⚠ ") + QString::fromStdString(row.warning);
                entries.push_back({label + QStringLiteral(" ") + matchElementValueText(element)
                        + (row.warning.empty() ? QString{} : QStringLiteral(" ⚠")),
                    tip, model::FeedSelection::part(element.id), partFamily(element.kind)});
                break;
            }
            }
        }
    }
    QStringList builtFrom;
    for (const auto& entry : entries)
        builtFrom.push_back(entry.text + QLatin1Char('\t') + entry.tip + QLatin1Char('\t') + key(entry.selection));
    if (builtFrom == builtFrom_ && !items_.empty()) return;
    builtFrom_ = builtFrom;
    // Later, not now: a chip may be the one whose click led here.
    const auto hadPointer = std::ranges::any_of(items_,
        [](const Item& item) { return item.widget->underMouse(); });
    for (auto& item : items_) {
        item.widget->removeEventFilter(this);
        item.widget->hide();
        item.widget->deleteLater();
    }
    items_.clear();
    while (auto* entry = row_->takeAt(0)) {
        if (auto* arrow = entry->widget()) {
            arrow->hide();
            arrow->deleteLater();
        }
        delete entry;
    }
    if (hadPointer && hovered_) hovered_({});
    const auto addArrow = [this] {
        auto* arrow = new QLabel(QStringLiteral("→"), content_);
        arrow->setForegroundRole(QPalette::PlaceholderText);
        row_->addWidget(arrow);
        arrow->show();
    };
    const auto swatchSize = fontMetrics().height() - 4;
    for (std::size_t index = 0; index < entries.size(); ++index) {
        const auto& entry = entries[index];
        if (index > 0) addArrow();
        QWidget* widget{};
        if (entry.selection.kind == model::FeedSelection::Kind::Part) {
            auto* chip = new Chip(content_);
            chip->setObjectName(QStringLiteral("smithNetworkChip"));
            chip->setText(entry.text);
            chip->setIcon(familySwatch(*entry.family, palette(), swatchSize));
            chip->setIconSize(QSize(swatchSize, swatchSize));
            chip->setAccessibleName(entry.tip.section(QLatin1Char('\n'), 0, 0));
            chip->setProperty("family", static_cast<int>(*entry.family));
            const auto selection = entry.selection;
            connect(chip, &QAbstractButton::clicked, this, [this, selection] { pick(selection); });
            widget = chip;
        } else {
            auto* label = new QLabel(entry.text, content_);
            label->setObjectName(entry.end ? QStringLiteral("smithNetworkEnd")
                                           : QStringLiteral("smithNetworkSlice"));
            if (entry.end) {
                auto bold = label->font();
                bold.setBold(true);
                label->setFont(bold);
            } else {
                label->setForegroundRole(QPalette::PlaceholderText);
                label->setCursor(Qt::PointingHandCursor);
            }
            widget = label;
        }
        widget->setToolTip(entry.tip);
        widget->setProperty("selectionId", QVariant::fromValue<qulonglong>(entry.selection.id));
        widget->installEventFilter(this);
        row_->addWidget(widget);
        // Shown now: a child made while the strip is on screen stays hidden until a queued show,
        // and the layout would size the content without it (the strip went blank after a run).
        widget->show();
        items_.push_back({widget, entry.text, entry.selection});
    }
    // One line high: what a chip needs, or a label's line where there is none.
    Chip probe(nullptr);
    probe.setText(QStringLiteral("C1"));
    probe.setIconSize(QSize(swatchSize, swatchSize));
    const auto lineHeight = std::max(probe.sizeHint().height(), fontMetrics().height() + 4);
    setFixedHeight(lineHeight);
    scroll_->setFixedHeight(lineHeight);
    showChecks();
    showHighlight();
    showScrollButtons();
}

void NetworkStrip::showChecks()
{
    QWidget* current{};
    for (const auto& item : items_) {
        auto* chip = qobject_cast<QAbstractButton*>(item.widget);
        const auto selected = item.selection.kind != model::FeedSelection::Kind::None
            && item.selection == selection_;
        if (chip) {
            chip->setChecked(selected);
            // The selection by weight too, not only the checked frame.
            auto weight = chip->font();
            weight.setBold(selected);
            chip->setFont(weight);
            if (selected) current = chip;
        } else if (item.selection.kind == model::FeedSelection::Kind::MainLine) {
            auto weight = item.widget->font();
            weight.setBold(selected);
            item.widget->setFont(weight);
            item.widget->setForegroundRole(selected ? QPalette::Text : QPalette::PlaceholderText);
            if (selected && !current) current = item.widget;
        }
    }
    // A bold chip is wider.
    content_->adjustSize();
    if (current) scroll_->ensureWidgetVisible(current, 16, 0);
}

void NetworkStrip::showScrollButtons()
{
    const auto* bar = scroll_->horizontalScrollBar();
    const auto overflow = bar->maximum() > 0;
    left_->setVisible(overflow);
    right_->setVisible(overflow);
    left_->setEnabled(bar->value() > bar->minimum());
    right_->setEnabled(bar->value() < bar->maximum());
    setProperty("scrollable", overflow);
}

void NetworkStrip::pick(const model::FeedSelection& selection)
{
    // A click on the selected chip keeps it selected.
    const auto changed = selection != selection_;
    selection_ = selection;
    showChecks();
    if (changed && selected_) selected_(selection);
}

void NetworkStrip::step(int direction)
{
    std::vector<std::size_t> chips;
    for (std::size_t index = 0; index < items_.size(); ++index) {
        if (items_[index].selection.kind == model::FeedSelection::Kind::Part) chips.push_back(index);
    }
    if (chips.empty()) return;
    auto at = std::ranges::find_if(chips,
        [this](std::size_t index) { return items_[index].selection == selection_; });
    std::size_t next{};
    if (at == chips.end()) next = direction > 0 ? chips.front() : chips.back();
    else {
        const auto position = static_cast<int>(at - chips.begin()) + direction;
        if (position < 0 || position >= static_cast<int>(chips.size())) return;
        next = chips[static_cast<std::size_t>(position)];
    }
    pick(items_[next].selection);
    items_[next].widget->setFocus(Qt::OtherFocusReason);
}

auto NetworkStrip::eventFilter(QObject* watched, QEvent* event) -> bool
{
    if (watched == content_ && event->type() == QEvent::LayoutRequest) {
        content_->adjustSize();
        return QWidget::eventFilter(watched, event);
    }
    if (watched == scroll_->viewport() && event->type() == QEvent::Wheel) {
        // The wheel scrolls sideways: there is nothing up or down.
        const auto* wheel = static_cast<QWheelEvent*>(event);
        const auto delta = wheel->angleDelta().y() != 0 ? wheel->angleDelta().y() : wheel->angleDelta().x();
        auto* bar = scroll_->horizontalScrollBar();
        bar->setValue(bar->value() - delta / 2);
        return true;
    }
    const auto item = std::ranges::find(items_, watched, &Item::widget);
    if (item == items_.end()) return QWidget::eventFilter(watched, event);
    const auto selection = item->selection;
    switch (event->type()) {
    case QEvent::Enter:
        if (hovered_ && selection.kind != model::FeedSelection::Kind::None) hovered_(selection);
        break;
    case QEvent::Leave:
        if (hovered_) hovered_({});
        break;
    case QEvent::MouseButtonRelease:
        // A slice selects the main line.
        if (selection.kind == model::FeedSelection::Kind::MainLine
            && static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton) {
            pick(selection);
            return true;
        }
        break;
    case QEvent::Wheel:
        return eventFilter(scroll_->viewport(), event);
    case QEvent::ShortcutOverride:
        // Escape clears the selection, as on the chart and the Feed page, rather than leave the
        // view, while there is one.
        if (static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape
            && selection_.kind != model::FeedSelection::Kind::None) {
            event->accept();
            return true;
        }
        break;
    case QEvent::KeyPress: {
        const auto keyPressed = static_cast<QKeyEvent*>(event)->key();
        if (keyPressed == Qt::Key_Escape && selection_.kind != model::FeedSelection::Kind::None) {
            pick({});
            return true;
        }
        if (keyPressed == Qt::Key_Left || keyPressed == Qt::Key_Right) {
            step(keyPressed == Qt::Key_Left ? -1 : 1);
            return true;
        }
        break;
    }
    default: break;
    }
    return QWidget::eventFilter(watched, event);
}

void NetworkStrip::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    showScrollButtons();
}

void NetworkStrip::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    // New swatches for a light or dark theme, on the chips there are; a new font needs a new
    // line height.
    if (event->type() == QEvent::PaletteChange) {
        for (const auto& item : items_) {
            auto* chip = qobject_cast<QAbstractButton*>(item.widget);
            if (!chip) continue;
            chip->setIcon(familySwatch(static_cast<PartFamily>(chip->property("family").toInt()),
                palette(), chip->iconSize().width()));
        }
    } else if (event->type() == QEvent::FontChange) {
        builtFrom_.clear();
        rebuild();
    }
}

}
