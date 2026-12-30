#include "ui/analysis/SmithChartWidget.h"

#include "analysis/FrequencyComparison.h"
#include "analysis/Touchstone.h"
#include "ui/DisplayFormat.h"
#include "ui/analysis/FeedPartStyle.h"
#include "ui/analysis/MeasuredData.h"

#include <QApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <utility>

namespace necwb::ui {

namespace {

constexpr auto HitRadius = 12.0;
// How near a handle, a part's path or its label a press must be.
constexpr auto HandleReach = 8.0;
// Γ moving less than this over half a wavelength, on screen, is a line matched there.
constexpr auto MatchedSpanPixels = 12.0;
// The zoom of one wheel notch.
constexpr auto WheelZoom = 1.25;
constexpr std::array GridResistances{0.2, 0.5, 1.0, 2.0, 5.0};
constexpr std::array GridReactances{0.2, 0.5, 1.0, 2.0, 5.0};

// A value that rounds to zero at these decimals, whichever side of it, shows as 0: never -0.00.
auto roundedToZero(double value, int decimals) -> bool
{
    return std::abs(value) < 0.5 * std::pow(10.0, -decimals);
}

auto formatValue(double value, int decimals) -> QString
{
    if (std::isinf(value)) return value > 0 ? QStringLiteral("∞") : QStringLiteral("−∞");
    if (!std::isfinite(value)) return QStringLiteral("—");
    return QString::number(roundedToZero(value, decimals) ? 0.0 : value, 'f', decimals);
}

auto formatImpedance(std::complex<double> impedance) -> QString
{
    const auto negative = impedance.imag() < 0.0 && !roundedToZero(impedance.imag(), 1);
    return QObject::tr("%1 %2 j%3 Ω").arg(formatValue(impedance.real(), 1),
        negative ? QStringLiteral("−") : QStringLiteral("+"),
        formatValue(std::abs(impedance.imag()), 1));
}

// A small arrowhead at a point, pointing along a direction.
auto arrowHead(QPointF tip, QPointF direction, double size) -> QPolygonF
{
    const auto length = std::hypot(direction.x(), direction.y());
    const auto unit = length > 0.0 ? direction / length : QPointF(1, 0);
    const QPointF normal(-unit.y(), unit.x());
    return {tip, tip - unit * size * 1.6 + normal * size, tip - unit * size * 1.6 - normal * size};
}

}

SmithChartWidget::SmithChartWidget(QWidget* parent)
    : QWidget(parent)
    , selectedFrequencyMHz_(std::numeric_limits<double>::quiet_NaN())
{
    setMinimumSize(240, 240);
    setMouseTracking(true);
    // A click gives it the keyboard, so Escape clears the selection made there.
    setFocusPolicy(Qt::ClickFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void SmithChartWidget::setTraces(std::vector<SmithTrace> traces, std::vector<SmithLivePoint> live,
    double referenceImpedanceOhms, const QString& plane)
{
    traces_ = std::move(traces);
    live_ = std::move(live);
    z0_ = referenceImpedanceOhms;
    title_ = tr("Smith · Z0 %1").arg(formatReferenceImpedance(z0_))
        + (plane.isEmpty() ? QString{} : QStringLiteral(" · ") + plane);
    filter();
}

void SmithChartWidget::setRange(std::optional<analysis::FrequencySpan> range)
{
    range_ = range;
    filter();
}

void SmithChartWidget::filter()
{
    shown_.clear();
    for (const auto& trace : traces_) {
        auto kept = trace;
        std::erase_if(kept.points, [this](const auto& point) { return !inRange(point.frequencyMHz); });
        shown_.push_back(std::move(kept));
    }
    shownLive_.clear();
    std::ranges::copy_if(live_, std::back_inserter(shownLive_),
        [this](const auto& live) { return inRange(live.point.frequencyMHz); });
    fitted_.reset();
    hovered_.reset();
    setProperties();
    update();
}

void SmithChartWidget::setSelectedFrequency(double frequencyMHz)
{
    selectedFrequencyMHz_ = frequencyMHz;
    setProperty("selectedFrequencyMHz", frequencyMHz);
    update();
}

void SmithChartWidget::setSwrCircle(double swr)
{
    swrCircle_ = swr;
    setProperty("swrCircle", swr);
    update();
}

void SmithChartWidget::setFrequencyActivatedCallback(std::function<void(double)> callback)
{
    activated_ = std::move(callback);
}

void SmithChartWidget::setPath(std::vector<SmithPathPart> path, bool complete)
{
    path_ = std::move(path);
    pathComplete_ = complete;
    std::erase_if(highlighted_, [this](int part) { return part >= static_cast<int>(path_.size()); });
    hoverHighlighted_.clear();
    if (hoveredPart_ && *hoveredPart_ >= static_cast<int>(path_.size())) setHoveredPart(std::nullopt);
    update();
    placeHint();
}

void SmithChartWidget::setHighlightedParts(std::vector<int> parts)
{
    if (parts == highlighted_) return;
    highlighted_ = std::move(parts);
    update();
}

void SmithChartWidget::setPartReadout(std::optional<SmithPartReadout> readout)
{
    partReadout_ = std::move(readout);
    update();
}

void SmithChartWidget::setPathLegend(const QString& text)
{
    if (text == pathLegend_) return;
    pathLegend_ = text;
    update();
}

void SmithChartWidget::setPathHoveredCallback(std::function<void(std::optional<int>)> callback)
{
    pathHovered_ = std::move(callback);
}

void SmithChartWidget::setHint(const QString& text)
{
    if (text.isEmpty()) {
        if (hint_) hint_->hide();
        setProperty("hintShown", false);
        return;
    }
    if (!hint_) {
        auto* frame = new QFrame(this);
        frame->setObjectName(QStringLiteral("smithHint"));
        frame->setFrameShape(QFrame::StyledPanel);
        // In the chart's own colours, as the readout is.
        frame->setBackgroundRole(QPalette::Base);
        frame->setForegroundRole(QPalette::Text);
        frame->setAutoFillBackground(true);
        auto* layout = new QHBoxLayout(frame);
        layout->setContentsMargins(6, 3, 2, 3);
        layout->setSpacing(4);
        auto* label = new QLabel(frame);
        label->setObjectName(QStringLiteral("smithHintText"));
        label->setWordWrap(true);
        label->setForegroundRole(QPalette::Text);
        auto small = smallFont();
        label->setFont(small);
        layout->addWidget(label, 1);
        auto* close = new QToolButton(frame);
        close->setObjectName(QStringLiteral("smithHintClose"));
        close->setText(QStringLiteral("×"));
        close->setAutoRaise(true);
        close->setToolTip(tr("Close this hint; it is not shown again"));
        close->setAccessibleName(tr("Close hint"));
        layout->addWidget(close, 0, Qt::AlignTop);
        connect(close, &QToolButton::clicked, this, [this] {
            hint_->hide();
            setProperty("hintShown", false);
            if (hintClosed_) hintClosed_();
        });
        hint_ = frame;
    }
    hint_->findChild<QLabel*>(QStringLiteral("smithHintText"))->setText(text);
    hint_->show();
    setProperty("hintShown", true);
    placeHint();
}

void SmithChartWidget::setHintClosedCallback(std::function<void()> callback)
{
    hintClosed_ = std::move(callback);
}

// At the foot of the chart, or another corner, clear of the markers, the legend and the ANT and
// RADIO words; never over the readout, which has its own room.
void SmithChartWidget::placeHint()
{
    if (!hint_ || hint_->isHidden()) return;
    layoutChart();
    const auto width = std::min(plotRect_.width() - 12.0, 340.0);
    auto* layout = hint_->layout();
    const auto height = layout->hasHeightForWidth()
        ? layout->totalHeightForWidth(static_cast<int>(width)) : hint_->sizeHint().height();
    std::vector<QRectF> avoid;
    if (const auto legend = legendRect(); !legend.isEmpty()) avoid.push_back(legend);
    const auto ends = endLabels();
    for (const auto& box : {ends.antBox, ends.radioBox}) {
        if (!box.isEmpty()) avoid.push_back(box);
    }
    const auto box = freeCorner(QSizeF(width, height), avoid).toAlignedRect();
    if (hint_->geometry() != box) hint_->setGeometry(box);
    setProperty("hintRect", QRectF(box));
}

void SmithChartWidget::setPathDraggedCallback(
    std::function<void(int, PathHandle, std::optional<std::complex<double>>, ChainEditStage)>
        callback)
{
    pathDragged_ = std::move(callback);
}

void SmithChartWidget::setPathClickedCallback(std::function<void(std::optional<int>)> callback)
{
    pathClicked_ = std::move(callback);
}

void SmithChartWidget::setHasSelection(bool selected)
{
    hasSelection_ = selected;
}

void SmithChartWidget::fitView()
{
    fitPending_ = true;
    hovered_.reset();
    update();
}

void SmithChartWidget::toggleFit()
{
    layoutChart();
    const auto fitted = fittedView();
    view_ = analysis::sameSmithView(view_, fitted) ? analysis::SmithView{} : fitted;
    hovered_.reset();
    setProperties();
    update();
}

void SmithChartWidget::showWholeChart()
{
    fitPending_ = false;
    view_ = {};
    hovered_.reset();
    update();
}

auto SmithChartWidget::exportImage() -> QPixmap
{
    auto live = std::exchange(live_, {});
    auto shownLive = std::exchange(shownLive_, {});
    auto hovered = std::exchange(hovered_, std::nullopt);
    auto fitted = std::exchange(fitted_, std::nullopt);
    auto highlighted = std::exchange(highlighted_, {});
    auto hoverHighlighted = std::exchange(hoverHighlighted_, {});
    // The hint is for the screen, not the image.
    const auto hinted = hint_ && !hint_->isHidden();
    if (hinted) hint_->hide();
    const auto image = grab();
    if (hinted) hint_->show();
    live_ = std::move(live);
    shownLive_ = std::move(shownLive);
    hovered_ = hovered;
    highlighted_ = std::move(highlighted);
    hoverHighlighted_ = std::move(hoverHighlighted);
    fitted_ = fitted;
    update();
    return image;
}

void SmithChartWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    placeHint();
}

void SmithChartWidget::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), palette().color(QPalette::Base));
    setProperties();
    endLabels_.clear();
    endLabelPositions_.clear();
    // The chart in its own area: nothing of it reaches the readout's.
    painter.save();
    painter.setClipRect(plotRect_);
    drawGrid(painter);
    if (swrCircle_ > 1.0) drawSwrCircle(painter);
    auto clipped = 0;
    // The overlay underneath, then the measured file, then the model on top.
    for (const auto& trace : shown_) {
        if (trace.reference) clipped += drawTrace(painter, trace);
    }
    for (const auto& trace : shown_) {
        if (trace.measured) clipped += drawTrace(painter, trace);
    }
    for (const auto& trace : shown_) {
        if (!trace.reference && !trace.measured) clipped += drawTrace(painter, trace);
    }
    setProperty("endLabels", endLabels_);
    setProperty("endLabelPositions", endLabelPositions_);
    drawLonePoints(painter);
    drawPath(painter);
    drawSelectedMarkers(painter);
    drawMeasuredMarker(painter);
    drawLivePoints(painter);
    drawHovered(painter);
    painter.restore();
    drawTitleAndLegend(painter);
    drawReadout(painter);
    drawNote(painter, clipped);
    setProperty("rimClippedCount", clipped);
    // The markers may have moved (a zoom, a pan, another path): the hint keeps clear of them.
    placeHint();
}

void SmithChartWidget::mouseMoveEvent(QMouseEvent* event)
{
    // The release went elsewhere, as when the grab was lost.
    if (pressedHandle_ && !(event->buttons() & Qt::LeftButton)) {
        cancelPress();
        return;
    }
    if (pressedHandle_ && !dragging_) {
        const auto moved = event->position() - pressedHandle_->at;
        if (moved.manhattanLength() < QApplication::startDragDistance()) return;
        // Far enough: the drag starts.
        dragging_ = true;
    }
    if (dragging_) {
        if (pathDragged_) {
            pathDragged_(pressedHandle_->part, pressedHandle_->handle,
                dragTarget(event->position()), ChainEditStage::Moving);
        }
        return;
    }
    if (!panFrom_) {
        const auto hit = handleAt(event->position(), event->modifiers());
        if (!hit) unsetCursor();
        else setCursor(hit->enabled ? Qt::OpenHandCursor : Qt::ForbiddenCursor);
        setProperty("pathHandleTip", handleTip(event->position()));
        hoverPath(event->position());
    }
    if (panFrom_) {
        layoutChart();
        const auto moved = event->position() - *panFrom_;
        panFrom_ = event->position();
        view_ = analysis::clampSmithView({view_.center
                - std::complex<double>(moved.x(), -moved.y()) / pixelsPerUnit(),
            view_.scale});
        setProperties();
        update();
        return;
    }
    const auto hit = nearestPoint(event->position(), true);
    if (hit.has_value() != hovered_.has_value()
        || (hit && (hit->frequencyMHz != hovered_->frequencyMHz
            || hit->impedance != hovered_->impedance))) {
        hovered_ = hit ? std::optional{*hit} : std::nullopt;
        hoveredTrace_ = hit ? hitTrace_ : -1;
        update();
    }
}

void SmithChartWidget::leaveEvent(QEvent*)
{
    setHoveredPart(std::nullopt);
    if (!hoverHighlighted_.empty()) {
        hoverHighlighted_.clear();
        update();
    }
    if (!hovered_) return;
    hovered_.reset();
    update();
}

void SmithChartWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) return;
    // The selected part's handle is pressed, and dragged once the pointer moves far enough; a
    // point within reach selects its frequency; anywhere else starts a pan, and selects the part
    // under the pointer if it is released without moving.
    if (const auto hit = handleAt(event->position(), event->modifiers())) {
        // A position that cannot be dragged here: its tooltip says where to set it.
        if (!hit->enabled) return;
        pressedHandle_ = PressedHandle{hit->part, hit->handle, event->position()};
        const auto centre = hit->handle == PathHandle::Value ? valueHandle(hit->part)
                                                             : positionHandle(hit->part);
        grip_ = centre.value_or(event->position()) - event->position();
        setCursor(Qt::ClosedHandCursor);
        qApp->installEventFilter(this);
        return;
    }
    if (const auto hit = nearestPoint(event->position(), false)) {
        if (activated_) activated_(hit->frequencyMHz);
        return;
    }
    panFrom_ = event->position();
    clickFrom_ = event->position();
    setCursor(Qt::ClosedHandCursor);
}

void SmithChartWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && pressedHandle_) {
        // A click without a drag leaves the part as it is.
        const auto target = dragTarget(event->position());
        const auto pressed = endPress();
        if (!pressed) return;
        if (pathDragged_) pathDragged_(pressed->part, pressed->handle, target, ChainEditStage::Done);
        return;
    }
    if (event->button() != Qt::LeftButton || !panFrom_) return;
    panFrom_.reset();
    unsetCursor();
    const auto from = std::exchange(clickFrom_, std::nullopt);
    if (!from || (event->position() - *from).manhattanLength() >= QApplication::startDragDistance())
        return;
    // A click on parts selects the nearest; again, where they overlap, the next one.
    const auto parts = partsAt(*from);
    if (parts.empty() || !pathClicked_) return;
    auto picked = parts.front();
    const auto selected = std::ranges::find_if(parts,
        [this](int part) { return path_[static_cast<std::size_t>(part)].selected; });
    if (selected != parts.end()) picked = std::next(selected) == parts.end() ? parts.front() : *std::next(selected);
    pathClicked_(picked);
}

auto SmithChartWidget::endPress() -> std::optional<PressedHandle>
{
    qApp->removeEventFilter(this);
    const auto pressed = std::exchange(pressedHandle_, std::nullopt);
    unsetCursor();
    if (!std::exchange(dragging_, false)) return std::nullopt;
    return pressed;
}

void SmithChartWidget::cancelPress()
{
    if (const auto pressed = endPress(); pressed && pathDragged_)
        pathDragged_(pressed->part, pressed->handle, std::nullopt, ChainEditStage::Cancelled);
}

auto SmithChartWidget::dragTarget(QPointF position) const -> std::optional<std::complex<double>>
{
    if (!pressedHandle_) return std::nullopt;
    // Back at the press, the part is as it was, whatever the inverse of its value would give.
    if ((position - pressedHandle_->at).manhattanLength() < QApplication::startDragDistance())
        return std::nullopt;
    return impedanceAt(position + grip_);
}

void SmithChartWidget::hideEvent(QHideEvent* event)
{
    if (pressedHandle_) cancelPress();
    QWidget::hideEvent(event);
}

auto SmithChartWidget::eventFilter(QObject* watched, QEvent* event) -> bool
{
    const auto type = event->type();
    // The window lost the focus mid-press: the release may never come.
    if (pressedHandle_ && type == QEvent::WindowDeactivate && watched == window()) {
        cancelPress();
        return QWidget::eventFilter(watched, event);
    }
    if (!pressedHandle_ || (type != QEvent::ShortcutOverride && type != QEvent::KeyPress)
        || static_cast<QKeyEvent*>(event)->key() != Qt::Key_Escape)
        return QWidget::eventFilter(watched, event);
    event->accept();
    // Escape puts the chain back as it was before the drag.
    if (type == QEvent::KeyPress) cancelPress();
    return true;
}

void SmithChartWidget::keyPressEvent(QKeyEvent* event)
{
    // With no drag under way, Escape clears the selection, here and on the Feed page.
    if (event->key() == Qt::Key_Escape && hasSelection_ && !pressedHandle_ && pathClicked_) {
        pathClicked_(std::nullopt);
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

auto SmithChartWidget::event(QEvent* event) -> bool
{
    if (event->type() == QEvent::ShortcutOverride && hasSelection_ && pathClicked_
        && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape
        && static_cast<QKeyEvent*>(event)->modifiers() == Qt::NoModifier) {
        event->accept();
        return true;
    }
    if (event->type() == QEvent::ToolTip) {
        const auto* help = static_cast<QHelpEvent*>(event);
        auto tip = handleTip(help->pos());
        // Over the path: what the piece is, where, and which way it goes.
        if (tip.isEmpty() && !path_.empty()) {
            if (const auto parts = partsAt(help->pos()); !parts.empty())
                tip = path_[static_cast<std::size_t>(parts.front())].tip;
        }
        // Over the readout, with the measured file's estimate warning in it: where to compare.
        if (tip.isEmpty() && property("readoutDrawnRect").toRectF().contains(help->pos())) {
            for (const auto& trace : traces_) {
                if (trace.measured && !trace.warningToolTip.isEmpty()) tip = trace.warningToolTip;
            }
        }
        setProperty("lastToolTip", tip);
        if (!tip.isEmpty()) {
            QToolTip::showText(help->globalPos(), tip, this);
            return true;
        }
    }
    return QWidget::event(event);
}

void SmithChartWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) toggleFit();
}

void SmithChartWidget::wheelEvent(QWheelEvent* event)
{
    const auto notches = event->angleDelta().y() / 120.0;
    if (notches == 0.0) return;
    layoutChart();
    view_ = analysis::zoomSmithView(view_, fromScreen(event->position()),
        std::pow(WheelZoom, notches));
    hovered_.reset();
    setProperties();
    update();
    event->accept();
}

void SmithChartWidget::layoutChart()
{
    // The readout gets room of its own, beside the chart on a wide widget and above it on a
    // narrow one, whichever leaves the chart bigger; the chart is drawn only in the rest, so the
    // readout never covers a trace, a path or a marker. The room is worked out from what the
    // readout can hold, not what it holds now: a point's lines for each trace at their widest,
    // and the selected part's line whenever there is a path. So hovering, selecting a part or
    // another frequency never moves the chart.
    const QRectF all(rect());
    const QFontMetricsF metrics(smallFont());
    readoutRect_ = {};
    readoutRows_ = 0;
    plotRect_ = all;
    QStringList lines;
    const auto several = std::ranges::count_if(traces_,
        [](const auto& trace) { return !trace.reference && !trace.measured; }) > 1;
    for (const auto& trace : traces_) {
        const auto named = several || trace.reference || trace.measured;
        lines.push_back((named ? trace.name + QStringLiteral(" · ") : QString{})
            + (live_.empty() ? QString{} : tr("live") + QStringLiteral(" · "))
            + (trace.measured ? tr("measured 999.999 MHz · Δ +999.9 kHz") : tr("999.999 MHz"))
            + (range_ ? tr(" · outside range") : QString{}));
        if (!trace.note.isEmpty()) lines.push_back(trace.note);
        if (!trace.warning.isEmpty()) lines.push_back(trace.warning);
        lines.push_back(QStringLiteral("−9999.9 − j9999.9 Ω"));
        lines.push_back(tr("|Γ| 0.000 ∠ −180.0°"));
        lines.push_back(tr("SWR 99.99 · RL 99.9 dB"));
        if (std::ranges::any_of(trace.points, [](const auto& point) { return point.chainLossDb.has_value(); }))
            lines.push_back(tr("Chain loss 99.99 dB"));
    }
    // The selected part's line is wrapped to the width; it does not set it.
    const auto partLine = tr("C10 · −999.9 − j999.9 Ω → −999.9 − j999.9 Ω · loss 99.99 dB");
    if (!lines.isEmpty() || !path_.empty()) {
        auto natural = metrics.horizontalAdvance(QStringLiteral("SWR 99.99 · RL 99.9 dB"));
        for (const auto& line : lines) natural = std::max(natural, metrics.horizontalAdvance(line));
        natural += 10.0;
        if (!path_.empty()) lines.push_back(partLine);
        const auto rows = [&](double width) {
            return std::max(static_cast<int>(wrapLines(lines, metrics, width - 10.0).size()), 5);
        };
        const auto gap = 6.0;
        // Beside: a column on the right.
        const auto sideWidth = std::min(natural, std::max(110.0, all.width() * 0.42));
        const auto sideRows = rows(sideWidth);
        const auto sideHeight = sideRows * metrics.height() + 6.0;
        const QRectF sidePlot = all.adjusted(0, 0, -(sideWidth + gap), 0);
        // Above: a band across the top, under the title where both do not fit on one line.
        const auto topWidth = std::min(natural, all.width() - 8.0);
        const auto topRows = rows(topWidth);
        QFont bold = font();
        bold.setBold(true);
        const QFontMetricsF titleMetrics(bold);
        const auto titleWidth = titleMetrics.horizontalAdvance(title_) + 12.0;
        const auto topY = titleWidth + topWidth + 8.0 > all.width() ? 4.0 + titleMetrics.height() + 2.0 : 4.0;
        const auto topHeight = topRows * metrics.height() + 6.0;
        const QRectF topPlot = all.adjusted(0, topY + topHeight + gap, 0, 0);
        const auto side = std::min(sidePlot.width(), sidePlot.height())
            >= std::min(topPlot.width(), topPlot.height());
        if (side) {
            readoutRect_ = QRectF(all.right() - sideWidth - 4.0, 4.0, sideWidth, sideHeight);
            readoutRows_ = static_cast<int>((all.height() - 8.0) / metrics.height());
            plotRect_ = sidePlot;
        } else {
            readoutRect_ = QRectF(all.right() - topWidth - 4.0, topY, topWidth, topHeight);
            readoutRows_ = topRows;
            plotRect_ = topPlot;
        }
    }
    // Room outside the rim for the reactance labels; the chart takes the rest.
    const auto margin = fontMetrics().height() * 1.6;
    radius_ = std::max(10.0, std::min(plotRect_.width(), plotRect_.height()) / 2.0 - margin);
    center_ = plotRect_.center();
    if (fitPending_) {
        view_ = fittedView();
        fitPending_ = false;
    }
}

auto SmithChartWidget::fittedView() const -> analysis::SmithView
{
    if (!fitted_) fitted_ = computeFittedView();
    return *fitted_;
}

// Everything in range: the model, the overlay, the measured file and the live points.
auto SmithChartWidget::computeFittedView() const -> analysis::SmithView
{
    std::vector<std::complex<double>> reflections;
    for (const auto& trace : shown_) {
        for (const auto& point : trace.points) {
            if (const auto reflection = reflectionOf(point)) reflections.push_back(*reflection);
        }
    }
    for (const auto& live : shownLive_) {
        if (const auto reflection = reflectionOf(live.point)) reflections.push_back(*reflection);
    }
    return analysis::fitSmithView(reflections);
}

auto SmithChartWidget::pixelsPerUnit() const -> double
{
    return radius_ * view_.scale;
}

auto SmithChartWidget::toScreen(std::complex<double> reflection) const -> QPointF
{
    const auto offset = (reflection - view_.center) * pixelsPerUnit();
    return {center_.x() + offset.real(), center_.y() - offset.imag()};
}

auto SmithChartWidget::fromScreen(QPointF position) const -> std::complex<double>
{
    return view_.center + std::complex<double>(position.x() - center_.x(),
        center_.y() - position.y()) / pixelsPerUnit();
}

// A point's reflection; one beyond the rim (a negative resistance) is pulled in to the rim
// and flagged.
auto SmithChartWidget::reflectionOf(const SmithPoint& point, bool* outside) const
    -> std::optional<std::complex<double>>
{
    auto reflection = analysis::reflectionCoefficient(point.impedance, z0_);
    if (!reflection || !std::isfinite(reflection->real()) || !std::isfinite(reflection->imag()))
        return std::nullopt;
    const auto magnitude = std::abs(*reflection);
    if (outside) *outside = magnitude > 1.0;
    if (magnitude > 1.0) *reflection /= magnitude;
    return reflection;
}

auto SmithChartWidget::place(const SmithPoint& point, bool* outside) const -> std::optional<QPointF>
{
    const auto reflection = reflectionOf(point, outside);
    if (!reflection) return std::nullopt;
    return toScreen(*reflection);
}

auto SmithChartWidget::circleRect(const analysis::SmithCircle& circle) const -> QRectF
{
    const auto centre = toScreen({circle.centerReal, circle.centerImaginary});
    const auto radius = circle.radius * pixelsPerUnit();
    return {centre.x() - radius, centre.y() - radius, 2 * radius, 2 * radius};
}

auto SmithChartWidget::smallFont() const -> QFont
{
    auto small = font();
    small.setPointSizeF(small.pointSizeF() * 0.8);
    return small;
}

auto SmithChartWidget::inRange(double frequencyMHz) const -> bool
{
    return !range_ || range_->contains(frequencyMHz);
}

void SmithChartWidget::drawGrid(QPainter& painter)
{
    auto gridColor = palette().color(QPalette::Mid);
    auto labelColor = palette().color(QPalette::Text);
    labelColor.setAlpha(130);
    const auto unit = circleRect({0.0, 0.0, 1.0});
    painter.save();
    QPainterPath inside;
    inside.addEllipse(unit);
    painter.setClipPath(inside);
    painter.setPen(QPen(gridColor, 1));
    painter.setBrush(Qt::NoBrush);
    for (const auto r : GridResistances)
        painter.drawEllipse(circleRect(analysis::constantResistanceCircle(r)));
    for (const auto x : GridReactances) {
        painter.drawEllipse(circleRect(analysis::constantReactanceCircle(x)));
        painter.drawEllipse(circleRect(analysis::constantReactanceCircle(-x)));
    }
    painter.drawLine(toScreen({-1.0, 0.0}), toScreen({1.0, 0.0}));
    painter.restore();
    painter.setPen(QPen(palette().color(QPalette::Text), 1.2));
    painter.drawEllipse(unit);

    painter.setFont(smallFont());
    painter.setPen(labelColor);
    const auto metrics = painter.fontMetrics();
    // A label is drawn only whole inside the chart and clear of those drawn before it, so
    // they thin out rather than collide at any zoom.
    std::vector<QRectF> placed;
    auto shownLabels = 0;
    const auto label = [&](const QRectF& box, const QString& text) {
        if (!plotRect_.contains(box)
            || std::ranges::any_of(placed, [&box](const auto& other) { return other.intersects(box); }))
            return;
        painter.drawText(box, Qt::AlignCenter, text);
        placed.push_back(box.adjusted(-2, -1, 2, 1));
        ++shownLabels;
    };
    for (const auto r : GridResistances) {
        // Just above the real axis, left of where the circle crosses it.
        const auto at = toScreen({(r - 1.0) / (r + 1.0), 0.0});
        const auto text = formatAxisTick(r, 0.1);
        const auto width = metrics.horizontalAdvance(text);
        label(QRectF(at.x() - width - 2, at.y() - 3 - metrics.height(), width, metrics.height()), text);
    }
    for (const auto x : GridReactances) {
        for (const auto sign : {1.0, -1.0}) {
            // Outside the rim where the arc meets it.
            const auto reflection = *analysis::reflectionCoefficient({0.0, sign * x}, 1.0);
            const auto direction = reflection / std::abs(reflection);
            const auto text = (sign > 0 ? QStringLiteral("+j") : QStringLiteral("−j"))
                + formatAxisTick(x, 0.1);
            const auto anchor = toScreen(direction * (1.0 + metrics.height() * 0.7 / pixelsPerUnit()));
            const auto width = metrics.horizontalAdvance(text);
            label(QRectF(anchor.x() - width / 2.0 - 1, anchor.y() - metrics.height() / 2.0,
                      width + 2, metrics.height()), text);
        }
    }
    setProperty("gridLabelCount", shownLabels);
    painter.setFont(font());
}

void SmithChartWidget::drawSwrCircle(QPainter& painter)
{
    const auto radius = analysis::reflectionMagnitudeForSwr(swrCircle_) * pixelsPerUnit();
    const auto centre = toScreen({});
    const auto color = chartTraceColor(ChartTrace::SwrCircle, isDarkBackground(palette()));
    painter.setPen(QPen(color, 1.5, Qt::DashLine));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(centre, radius, radius);
    painter.setFont(smallFont());
    // The quiet circle, a readable label.
    auto label = palette().color(QPalette::Text);
    label.setAlpha(160);
    painter.setPen(label);
    painter.drawText(QRectF(centre.x() - 60, centre.y() - radius - painter.fontMetrics().height(),
        120, painter.fontMetrics().height()), Qt::AlignHCenter | Qt::AlignBottom,
        tr("SWR %1").arg(formatAxisTick(swrCircle_, 0.1)));
    painter.setFont(font());
}

// Returns how many points were pulled in to the rim.
auto SmithChartWidget::drawTrace(QPainter& painter, const SmithTrace& trace) -> int
{
    auto clipped = 0;
    QPainterPath path;
    auto started = false;
    std::vector<QPointF> placed;
    auto color = trace.color;
    if (trace.reference) color.setAlpha(105);
    const auto chartCentre = toScreen({});
    for (const auto& point : trace.points) {
        auto outside = false;
        const auto at = place(point, &outside);
        if (!at) {
            started = false;
            continue;
        }
        if (point.breakBefore) started = false;
        if (outside) ++clipped;
        placed.push_back(*at);
        if (!started) path.moveTo(*at);
        else path.lineTo(*at);
        started = true;
        if (outside) {
            // An open triangle on the rim, pointing out: this point lies beyond it.
            painter.setPen(QPen(color, 1.5));
            painter.setBrush(Qt::NoBrush);
            const auto out = *at - chartCentre;
            const auto length = std::hypot(out.x(), out.y());
            const auto unit = length > 0 ? out / length : QPointF(1, 0);
            const QPointF normal(-unit.y(), unit.x());
            painter.drawPolygon(QPolygonF{*at + unit * 12, *at + unit * 3 + normal * 5,
                *at + unit * 3 - normal * 5});
        }
    }
    painter.setPen(QPen(color, trace.reference ? 1.5 : 2.0,
        trace.reference ? Qt::DashLine : trace.measured ? Qt::DashDotLine : Qt::SolidLine));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(path);
    if (trace.reference || trace.measured || placed.size() < 2) return clipped;
    painter.setBrush(color);
    painter.setPen(QPen(color, 1));
    for (const auto& at : placed) painter.drawEllipse(at, 2.2, 2.2);
    drawEnds(painter, trace, placed);
    return clipped;
}

// The sweep's direction: a square at the start, an arrowhead at the end, each with its
// frequency.
void SmithChartWidget::drawEnds(QPainter& painter, const SmithTrace& trace,
    const std::vector<QPointF>& placed)
{
    const auto& first = placed.front();
    const auto& last = placed.back();
    painter.setPen(QPen(palette().color(QPalette::Base), 1));
    painter.setBrush(trace.color);
    painter.drawRect(QRectF(first.x() - 4, first.y() - 4, 8, 8));
    const auto direction = last - placed[placed.size() - 2];
    const auto length = std::hypot(direction.x(), direction.y());
    if (length > 0.0) {
        const auto unit = direction / length;
        const QPointF normal(-unit.y(), unit.x());
        painter.drawPolygon(QPolygonF{last + unit * 6, last - unit * 6 + normal * 5,
            last - unit * 6 - normal * 5});
    }
    painter.setFont(smallFont());
    painter.setPen(trace.color.darker(115));
    const auto label = [&](const QPointF& at, double frequency) {
        const auto text = formatDecimal(frequency);
        painter.drawText(at + QPointF(7, -6), text);
        endLabels_.push_back(text);
        endLabelPositions_.push_back(at);
    };
    label(first, trace.points.front().frequencyMHz);
    label(last, trace.points.back().frequencyMHz);
    painter.setFont(font());
}

// A piece of a trace with one drawable point has no line: it gets a marker of its own, a dot
// for the model, a hollow diamond for the overlay and a filled one for the measured file. The
// pieces are drawTrace's: a trace is cut at a point it cannot place and, for a measured file,
// where samples were dropped (breakBefore), so a sample left alone between two gaps is still
// drawn, as on the sweep plots.
void SmithChartWidget::drawLonePoints(QPainter& painter)
{
    auto model = 0;
    auto reference = 0;
    auto measured = 0;
    QVariantList measuredPositions;
    for (const auto& trace : shown_) {
        // Each piece's drawable points: one alone is a lone point.
        std::vector<std::vector<QPointF>> pieces(1);
        for (const auto& point : trace.points) {
            const auto at = place(point);
            if (!at || point.breakBefore) {
                if (!pieces.back().empty()) pieces.emplace_back();
            }
            if (at) pieces.back().push_back(*at);
        }
        for (const auto& piece : pieces) {
            if (piece.size() != 1) continue;
            const auto at = piece.front();
            if (trace.reference || trace.measured) {
                auto color = trace.color;
                if (trace.reference) color.setAlpha(170);
                painter.setPen(trace.reference ? QPen(color, 2)
                                               : QPen(palette().color(QPalette::Base), 1.5));
                painter.setBrush(trace.reference ? QBrush(Qt::NoBrush) : QBrush(color));
                painter.drawPolygon(QPolygonF{at + QPointF(0, -6.5), at + QPointF(6.5, 0),
                    at + QPointF(0, 6.5), at + QPointF(-6.5, 0)});
                if (trace.measured) measuredPositions.push_back(at);
                ++(trace.reference ? reference : measured);
                continue;
            }
            painter.setPen(QPen(palette().color(QPalette::Base), 1.5));
            painter.setBrush(trace.color);
            painter.drawEllipse(at, 5.0, 5.0);
            ++model;
        }
    }
    setProperty("loneMarkerCount", model);
    setProperty("loneReferenceMarkerCount", reference);
    setProperty("loneMeasuredMarkerCount", measured);
    setProperty("loneMeasuredMarkerPositions", measuredPositions);
}

// The measured sample nearest the selected frequency, from the whole file, so the readout
// follows At: outside the range too; null when no sample stands for At: (outside the file, or
// farther from the nearest sample than half the sample spacing there, dropped samples counting
// as neighbours: analysis::measuredSampleNear). No interpolation: the sample's own values, with the gap to At:.
auto SmithChartWidget::nearestMeasured(const SmithTrace& trace, double* deltaMHz,
    bool* covered) const -> const SmithPoint*
{
    if (covered) *covered = false;
    if (!trace.measured || trace.points.empty() || !std::isfinite(selectedFrequencyMHz_))
        return nullptr;
    const auto near = analysis::measuredSampleNear(trace.points.size(),
        [&trace](std::size_t index) { return trace.points[index].frequencyMHz; },
        selectedFrequencyMHz_, trace.holesMHz);
    if (deltaMHz) *deltaMHz = near.deltaMHz;
    if (covered) *covered = near.covered;
    if (!near.index || !near.covered) return nullptr;
    return &trace.points[*near.index];
}

// A diamond ring at the measured point nearest At:, when it is in range.
void SmithChartWidget::drawMeasuredMarker(QPainter& painter)
{
    auto frequency = std::numeric_limits<double>::quiet_NaN();
    for (const auto& trace : traces_) {
        const auto* nearest = nearestMeasured(trace);
        const auto at = nearest && inRange(nearest->frequencyMHz) ? place(*nearest) : std::nullopt;
        if (!at) continue;
        const QPolygonF diamond{*at + QPointF(0, -9), *at + QPointF(9, 0),
            *at + QPointF(0, 9), *at + QPointF(-9, 0)};
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(palette().color(QPalette::Base), 4));
        painter.drawPolygon(diamond);
        painter.setPen(QPen(trace.color, 2));
        painter.drawPolygon(diamond);
        frequency = nearest->frequencyMHz;
    }
    setProperty("measuredMarkerFrequencyMHz", frequency);
}

void SmithChartWidget::drawSelectedMarkers(QPainter& painter)
{
    auto count = 0;
    QPointF first;
    for (const auto& trace : shown_) {
        if (trace.reference || trace.measured) continue;
        for (const auto& point : trace.points) {
            if (!nearlyEqual(point.frequencyMHz, selectedFrequencyMHz_)) continue;
            const auto at = place(point);
            if (!at) continue;
            painter.setPen(QPen(palette().color(QPalette::Base), 4));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(*at, 8.0, 8.0);
            painter.setPen(QPen(palette().color(QPalette::Text), 2));
            painter.drawEllipse(*at, 8.0, 8.0);
            painter.setPen(Qt::NoPen);
            painter.setBrush(trace.color);
            painter.drawEllipse(*at, 3.5, 3.5);
            if (count++ == 0) first = *at;
        }
    }
    setProperty("selectedMarkerCount", count);
    setProperty("selectedMarkerPosition", first);
}

void SmithChartWidget::drawLivePoints(QPainter& painter)
{
    auto count = 0;
    for (const auto& live : shownLive_) {
        const auto at = place(live.point);
        if (!at) continue;
        painter.setPen(QPen(shown_[static_cast<std::size_t>(live.trace)].color, 2));
        painter.setBrush(palette().color(QPalette::Base));
        painter.drawEllipse(*at, 5.5, 5.5);
        ++count;
    }
    setProperty("liveMarkerCount", count);
}

// The chain at At:, part by part, each in its family's colour (the series line dashed) with its
// label and an arrowhead at its radio end; the parts hovered here or on the network strip with a
// halo; the selected part heavier inside a ring in the base colour, with its handles: a circle at
// its end for its value, a square at its start for its position along the main line (hollow
// where the line is matched and it cannot be dragged). ANT and RADIO mark the path's ends.
void SmithChartWidget::drawPath(QPainter& painter)
{
    QVariantList starts;
    QVariantList middles;
    QVariantList ends;
    QVariantList labelsAt;
    QVariantList selected;
    QVariantList colors;
    QVariantList highlightedParts;
    auto parts = 0;
    auto arrows = 0;
    const auto labels = labelRects();
    const auto lit = [this](int index) {
        return std::ranges::find(highlighted_, index) != highlighted_.end()
            || std::ranges::find(hoverHighlighted_, index) != hoverHighlighted_.end();
    };
    for (std::size_t index = 0; index < path_.size(); ++index) {
        const auto& part = path_[index];
        const auto line = pathPolygon(static_cast<int>(index));
        starts.push_back(line.isEmpty() ? QVariant{} : QVariant(line.front()));
        middles.push_back(line.isEmpty() ? QVariant{} : QVariant(line[line.size() / 2]));
        ends.push_back(line.isEmpty() ? QVariant{} : QVariant(line.back()));
        labelsAt.push_back(labels[index].isEmpty() ? QVariant{} : QVariant(labels[index].center()));
        colors.push_back(part.color);
        if (line.size() < 2) continue;
        ++parts;
        const auto color = part.color.isValid() ? part.color : palette().color(QPalette::Text);
        const auto isPart = !part.label.isEmpty();
        painter.setBrush(Qt::NoBrush);
        if (lit(static_cast<int>(index))) {
            highlightedParts.push_back(static_cast<int>(index));
            auto halo = color;
            halo.setAlpha(70);
            painter.setPen(QPen(halo, 10.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.drawPolyline(line);
        }
        // The selected part, or the main line's slices, heavier inside a ring in the base colour,
        // so the emphasis does not rest on colour alone.
        if (part.selected) {
            selected.push_back(static_cast<int>(index));
            painter.setPen(QPen(palette().color(QPalette::Base), 7.5, Qt::SolidLine, Qt::RoundCap));
            painter.drawPolyline(line);
        }
        const auto width = (isPart ? 3.0 : 2.0) + (part.selected ? 1.5 : 0.0);
        painter.setPen(QPen(color, width, part.style, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPolyline(line);
        if (isPart) {
            // Which way the impedance moves, antenna to radio, where the path is long enough on
            // screen to show it.
            auto from = line.size() - 2;
            while (from > 0 && QLineF(line[from], line.back()).length() < 3.0) --from;
            const auto direction = line.back() - line[from];
            auto length = 0.0;
            for (qsizetype point = 1; point < line.size(); ++point)
                length += QLineF(line[point - 1], line[point]).length();
            if (length >= 12.0 && QLineF(line[from], line.back()).length() > 0.5) {
                painter.setPen(QPen(color, 1.0));
                painter.setBrush(color);
                painter.drawPolygon(arrowHead(line.back(), direction, 3.5));
                painter.setBrush(Qt::NoBrush);
                ++arrows;
            }
        }
        if (!labels[index].isEmpty()) {
            painter.setFont(smallFont());
            if (part.selected) {
                auto bold = smallFont();
                bold.setBold(true);
                painter.setFont(bold);
            }
            painter.setPen(color);
            painter.drawText(labels[index], Qt::AlignLeft | Qt::AlignVCenter, part.label);
            painter.setFont(font());
        }
    }
    drawPathEnds(painter);
    // The selected part's handles, over every path.
    QVariant valueAt;
    QVariant positionAt;
    auto positionOn = false;
    if (const auto part = selectedPart()) {
        const QColor ring(Qt::white);
        if (const auto at = positionHandle(*part)) {
            positionOn = positionEnabled(*part);
            auto line = palette().color(QPalette::Text);
            painter.setPen(QPen(ring, 3.0));
            painter.setBrush(Qt::NoBrush);
            const QRectF square(*at - QPointF(3.5, 3.5), QSizeF(7.0, 7.0));
            painter.drawRect(square);
            painter.setPen(QPen(line, 1.5));
            painter.setBrush(positionOn ? QBrush(line) : QBrush(Qt::NoBrush));
            painter.drawRect(square);
            positionAt = *at;
        }
        if (const auto at = valueHandle(*part)) {
            const auto& shown = path_[static_cast<std::size_t>(*part)];
            painter.setPen(QPen(ring, 1.5));
            painter.setBrush(shown.color.isValid() ? shown.color : palette().color(QPalette::Text));
            painter.drawEllipse(*at, 5.0, 5.0);
            valueAt = *at;
        }
    }
    setProperty("pathPartCount", parts);
    setProperty("pathStarts", starts);
    setProperty("pathMiddles", middles);
    setProperty("pathEnds", ends);
    setProperty("pathLabelPositions", labelsAt);
    setProperty("pathSelectedParts", selected);
    setProperty("pathColors", colors);
    setProperty("pathHighlightedParts", highlightedParts);
    setProperty("pathArrowCount", arrows);
    setProperty("valueHandle", valueAt);
    setProperty("positionHandle", positionAt);
    setProperty("positionHandleEnabled", positionOn);
    QStringList labelTexts;
    for (const auto& part : path_) labelTexts.push_back(part.label);
    setProperty("pathLabels", labelTexts);
}

// ANT where the path leaves the feedpoint, RADIO where it reaches the radio: each word on the side
// away from the other end. Where the two ends meet, or nearly, the words go on opposite sides of
// the point, and they never sit on each other, inside the chart or at its edge. A path that stops
// short (a part that cannot be worked out) has no RADIO.
auto SmithChartWidget::endLabels() const -> EndLabels
{
    EndLabels ends;
    for (std::size_t index = 0; index < path_.size(); ++index) {
        const auto line = pathPolygon(static_cast<int>(index));
        if (line.isEmpty()) continue;
        if (!ends.ant) ends.ant = line.front();
        ends.radio = line.back();
    }
    if (!pathComplete_) ends.radio.reset();
    auto bold = smallFont();
    bold.setBold(true);
    const QFontMetricsF metrics(bold);
    const auto box = [&](QPointF at, const QString& text, QPointF away) {
        QRectF placed(0, 0, metrics.horizontalAdvance(text) + 4, metrics.height());
        placed.moveCenter(at + QPointF(away.x() * (placed.width() / 2.0 + 8.0),
                                   away.y() * (placed.height() / 2.0 + 4.0)));
        // Whole inside the chart.
        placed.moveLeft(std::clamp(placed.left(), plotRect_.left(),
            std::max(plotRect_.left(), plotRect_.right() - placed.width())));
        placed.moveTop(std::clamp(placed.top(), plotRect_.top(),
            std::max(plotRect_.top(), plotRect_.bottom() - placed.height())));
        return placed;
    };
    const auto away = [](QPointF from, QPointF to) {
        const auto direction = from - to;
        return QPointF(direction.x() >= 0.0 ? 1.0 : -1.0, direction.y() >= 0.0 ? 1.0 : -1.0);
    };
    const auto together = ends.ant && ends.radio
        && std::hypot(ends.ant->x() - ends.radio->x(), ends.ant->y() - ends.radio->y()) < 16.0;
    // Together: ANT up and left, RADIO down and right, each in its own half.
    const auto antAway = together ? QPointF(-1, -1) : ends.radio ? away(*ends.ant, *ends.radio)
                                                                 : QPointF(-1, -1);
    if (ends.ant) ends.antBox = box(*ends.ant, tr("ANT"), antAway);
    if (ends.radio) {
        const auto radioAway = together || !ends.ant ? QPointF(1, 1) : away(*ends.radio, *ends.ant);
        ends.radioBox = box(*ends.radio, tr("RADIO"), radioAway);
        // Pushed against the same edge, the words could still meet: RADIO goes past ANT.
        if (!ends.antBox.isEmpty() && ends.radioBox.intersects(ends.antBox.adjusted(-2, -2, 2, 2))) {
            const auto below = ends.antBox.bottom() + 2.0 + ends.radioBox.height() <= plotRect_.bottom();
            ends.radioBox.moveTop(below ? ends.antBox.bottom() + 2.0
                                        : ends.antBox.top() - 2.0 - ends.radioBox.height());
        }
    }
    return ends;
}

void SmithChartWidget::drawPathEnds(QPainter& painter)
{
    const auto ends = endLabels();
    const auto mark = [&](QPointF at, const QString& text, const QRectF& box) {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(palette().color(QPalette::Base), 3.5));
        painter.drawEllipse(at, 4.5, 4.5);
        painter.setPen(QPen(palette().color(QPalette::Text), 1.5));
        painter.drawEllipse(at, 4.5, 4.5);
        auto bold = smallFont();
        bold.setBold(true);
        painter.setFont(bold);
        auto background = palette().color(QPalette::Base);
        background.setAlpha(190);
        painter.setPen(Qt::NoPen);
        painter.setBrush(background);
        painter.drawRoundedRect(box, 2, 2);
        painter.setPen(palette().color(QPalette::Text));
        painter.drawText(box, Qt::AlignCenter, text);
        painter.setFont(font());
    };
    if (ends.ant) mark(*ends.ant, tr("ANT"), ends.antBox);
    if (ends.radio) mark(*ends.radio, tr("RADIO"), ends.radioBox);
    setProperty("antMarker", ends.ant ? QVariant(*ends.ant) : QVariant{});
    setProperty("radioMarker", ends.radio ? QVariant(*ends.radio) : QVariant{});
    setProperty("antLabelRect", ends.antBox);
    setProperty("radioLabelRect", ends.radioBox);
}

auto SmithChartWidget::pathPolygon(int part) const -> QPolygonF
{
    QPolygonF line;
    for (const auto impedance : path_[static_cast<std::size_t>(part)].impedances) {
        if (const auto at = place({0.0, impedance, std::nullopt})) line.push_back(*at);
    }
    return line;
}

auto SmithChartWidget::labelRects() const -> std::vector<QRectF>
{
    std::vector<QRectF> boxes(path_.size());
    const QFontMetricsF metrics(smallFont());
    std::vector<QRectF> placed;
    const auto area = plotRect_;
    // Clear of the ANT and RADIO words too.
    const auto ends = endLabels();
    for (const auto& box : {ends.antBox, ends.radioBox}) {
        if (!box.isEmpty()) placed.push_back(box);
    }
    for (std::size_t index = 0; index < path_.size(); ++index) {
        const auto& part = path_[index];
        if (part.label.isEmpty()) continue;
        const auto line = pathPolygon(static_cast<int>(index));
        if (line.size() < 2) continue;
        const QSizeF size(metrics.horizontalAdvance(part.label) + 4, metrics.height());
        // Beside the middle of its path first, then beside its thirds, above or below, right or
        // left; the first that is whole on the chart and clear of the labels already placed.
        std::vector<QRectF> candidates;
        for (const auto at : {line.size() / 2, line.size() / 3, 2 * line.size() / 3}) {
            const auto anchor = line[std::min(at, line.size() - 1)];
            for (const QPointF offset : {QPointF(4, -size.height() - 2), QPointF(4, 2),
                     QPointF(-size.width() - 4, -size.height() - 2),
                     QPointF(-size.width() - 4, 2)})
                candidates.emplace_back(anchor + offset, size);
        }
        auto chosen = candidates.front();
        for (const auto& candidate : candidates) {
            if (area.contains(candidate)
                && std::ranges::none_of(placed,
                    [&candidate](const auto& other) { return other.intersects(candidate); })) {
                chosen = candidate;
                break;
            }
        }
        boxes[index] = chosen;
        placed.push_back(chosen);
    }
    return boxes;
}

void SmithChartWidget::hoverPath(QPointF position)
{
    std::vector<int> lit;
    const auto parts = path_.empty() ? std::vector<int>{} : partsAt(position);
    if (!parts.empty()) {
        // A slice of the main line lights every slice: they are one line.
        if (path_[static_cast<std::size_t>(parts.front())].label.isEmpty()) {
            for (std::size_t index = 0; index < path_.size(); ++index) {
                if (path_[index].label.isEmpty()) lit.push_back(static_cast<int>(index));
            }
        } else {
            lit.push_back(parts.front());
        }
    }
    setHoveredPart(parts.empty() ? std::nullopt : std::optional{parts.front()});
    if (lit == hoverHighlighted_) return;
    hoverHighlighted_ = std::move(lit);
    update();
}

void SmithChartWidget::setHoveredPart(std::optional<int> part)
{
    if (part == hoveredPart_) return;
    hoveredPart_ = part;
    setProperty("pathHoveredPart", part ? QVariant(*part) : QVariant{});
    if (pathHovered_) pathHovered_(part);
}

auto SmithChartWidget::selectedPart() const -> std::optional<int>
{
    for (std::size_t index = 0; index < path_.size(); ++index) {
        const auto& part = path_[index];
        if (part.selected && !part.label.isEmpty()) return static_cast<int>(index);
    }
    return std::nullopt;
}

auto SmithChartWidget::valueHandle(int part) const -> std::optional<QPointF>
{
    const auto& shown = path_[static_cast<std::size_t>(part)];
    if (!shown.draggable || !shown.selected || shown.impedances.empty() || !pathDragged_)
        return std::nullopt;
    return place({0.0, shown.impedances.back(), std::nullopt});
}

auto SmithChartWidget::positionHandle(int part) const -> std::optional<QPointF>
{
    const auto& shown = path_[static_cast<std::size_t>(part)];
    if (!shown.positionDraggable || !shown.selected || shown.impedances.empty() || !pathDragged_)
        return std::nullopt;
    return place({0.0, shown.impedances.front(), std::nullopt});
}

auto SmithChartWidget::positionEnabled(int part) const -> bool
{
    // Γ must move far enough over half a wavelength to be dragged by eye.
    return path_[static_cast<std::size_t>(part)].positionSpan * pixelsPerUnit() >= MatchedSpanPixels;
}

auto SmithChartWidget::handleAt(QPointF position, Qt::KeyboardModifiers modifiers)
    -> std::optional<HandleHit>
{
    layoutChart();
    const auto part = selectedPart();
    if (!part) return std::nullopt;
    const auto within = [&position](const std::optional<QPointF>& at) {
        return at && std::hypot(at->x() - position.x(), at->y() - position.y()) <= HandleReach;
    };
    const auto value = within(valueHandle(*part));
    const auto along = within(positionHandle(*part));
    if (along && (!value || (modifiers & Qt::ShiftModifier)))
        return HandleHit{*part, PathHandle::Position, positionEnabled(*part)};
    if (value) return HandleHit{*part, PathHandle::Value, true};
    return std::nullopt;
}

auto SmithChartWidget::handleTip(QPointF position) -> QString
{
    layoutChart();
    const auto part = selectedPart();
    if (!part) return {};
    const auto within = [&position](const std::optional<QPointF>& at) {
        return at && std::hypot(at->x() - position.x(), at->y() - position.y()) <= HandleReach;
    };
    const auto& shown = path_[static_cast<std::size_t>(*part)];
    const auto value = within(valueHandle(*part));
    const auto along = within(positionHandle(*part));
    const auto matched = tr("Line is matched here: set the position on the Feed page");
    if (value && along) {
        return positionEnabled(*part)
            ? tr("Drag: %1 value · Shift+drag: position").arg(shown.label)
            : tr("Drag: %1 value · %2").arg(shown.label, matched);
    }
    if (value) return tr("Drag: %1 value").arg(shown.label);
    if (along) {
        return positionEnabled(*part)
            ? tr("Drag: %1 position along %2").arg(shown.label, shown.lineName)
            : matched;
    }
    return {};
}

auto SmithChartWidget::partsAt(QPointF position) -> std::vector<int>
{
    layoutChart();
    // Each part by how near its path or label comes; a slice of the main line only where no
    // part is in reach.
    std::vector<std::pair<double, int>> parts;
    std::vector<std::pair<double, int>> slices;
    const auto labels = labelRects();
    for (std::size_t index = 0; index < path_.size(); ++index) {
        const auto line = pathPolygon(static_cast<int>(index));
        if (line.isEmpty()) continue;
        auto nearest = std::numeric_limits<double>::infinity();
        for (qsizetype point = 0; point < line.size(); ++point) {
            const auto a = line[point];
            const auto b = point + 1 < line.size() ? line[point + 1] : a;
            const auto along = b - a;
            const auto length = QPointF::dotProduct(along, along);
            const auto t = length > 0.0
                ? std::clamp(QPointF::dotProduct(position - a, along) / length, 0.0, 1.0) : 0.0;
            const auto offset = a + t * along - position;
            nearest = std::min(nearest, std::hypot(offset.x(), offset.y()));
        }
        const auto& part = path_[index];
        if (!labels[index].isEmpty() && labels[index].contains(position))
            nearest = 0.0;
        if (nearest > HandleReach) continue;
        (part.label.isEmpty() ? slices : parts).emplace_back(nearest, static_cast<int>(index));
    }
    if (parts.empty()) parts = std::move(slices);
    std::ranges::stable_sort(parts, {}, &std::pair<double, int>::first);
    std::vector<int> found;
    for (const auto& [distance, index] : parts) found.push_back(index);
    return found;
}

auto SmithChartWidget::impedanceAt(QPointF position) const -> std::optional<std::complex<double>>
{
    auto reflection = fromScreen(position);
    // Past the rim there is no passive impedance: hold to just inside it.
    if (std::abs(reflection) > 0.999) reflection *= 0.999 / std::abs(reflection);
    return analysis::impedanceFromReflection(reflection, z0_);
}

void SmithChartWidget::drawHovered(QPainter& painter)
{
    if (!hovered_) return;
    const auto at = place(*hovered_);
    if (!at) return;
    painter.setPen(QPen(palette().color(QPalette::Text), 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(*at, 6.0, 6.0);
}

auto SmithChartWidget::legendLines() const -> std::vector<LegendLine>
{
    std::vector<LegendLine> lines;
    // With a path, every trace is named, so the swept curve and the path are told apart;
    // without one, only where there is more than one trace.
    const auto path = !pathLegend_.isEmpty() && !path_.empty();
    if (traces_.size() > 1 || path) {
        for (const auto& trace : traces_) {
            auto color = trace.color;
            if (trace.reference) color.setAlpha(105);
            lines.push_back({trace.note.isEmpty() ? trace.name
                                                  : trace.name + QStringLiteral(" · ") + trace.note,
                color,
                trace.reference ? Qt::DashLine : trace.measured ? Qt::DashDotLine : Qt::SolidLine});
        }
    }
    if (path) lines.push_back({pathLegend_, {}, Qt::SolidLine, true});
    if (!shownLive_.empty())
        lines.push_back({tr("live"), palette().color(QPalette::Text), Qt::SolidLine, false, true});
    return lines;
}

auto SmithChartWidget::markerPoints() const -> std::vector<QPointF>
{
    std::vector<QPointF> points;
    const auto ends = endLabels();
    if (ends.ant) points.push_back(*ends.ant);
    if (ends.radio) points.push_back(*ends.radio);
    for (const auto& trace : shown_) {
        if (trace.measured) {
            if (const auto* nearest = nearestMeasured(trace)) {
                if (const auto at = place(*nearest)) points.push_back(*at);
            }
            continue;
        }
        if (trace.reference || trace.points.empty()) continue;
        // The sweep's start and end markers, and the At: ring.
        for (const auto* point : {&trace.points.front(), &trace.points.back()}) {
            if (const auto at = place(*point)) points.push_back(*at);
        }
        for (const auto& point : trace.points) {
            if (!nearlyEqual(point.frequencyMHz, selectedFrequencyMHz_)) continue;
            if (const auto at = place(point)) points.push_back(*at);
        }
    }
    for (const auto& live : shownLive_) {
        if (const auto at = place(live.point)) points.push_back(*at);
    }
    // The selected part's handles.
    if (const auto part = selectedPart()) {
        if (const auto at = valueHandle(*part)) points.push_back(*at);
        if (const auto at = positionHandle(*part)) points.push_back(*at);
    }
    return points;
}

auto SmithChartWidget::freeCorner(QSizeF size, const std::vector<QRectF>& avoid) const -> QRectF
{
    QFont bold = font();
    bold.setBold(true);
    const auto titleBottom = 6.0 + QFontMetricsF(bold).height();
    const auto noteHeight = QFontMetricsF(smallFont()).height() + 6.0;
    const auto top = std::max(plotRect_.top() + 4.0, titleBottom);
    const auto bottom = plotRect_.bottom() - noteHeight - size.height();
    const std::array corners{QPointF(plotRect_.left() + 6.0, top),
        QPointF(plotRect_.left() + 6.0, bottom),
        QPointF(plotRect_.right() - 6.0 - size.width(), bottom),
        QPointF(plotRect_.right() - 6.0 - size.width(), top)};
    const auto markers = markerPoints();
    for (const auto& corner : corners) {
        const QRectF box(corner, size);
        // A marker's ring and its word are about 12 px across.
        const auto clear = std::ranges::none_of(markers,
            [&box](const QPointF& at) { return box.adjusted(-12, -12, 12, 12).contains(at); })
            && std::ranges::none_of(avoid, [&box](const QRectF& other) { return other.intersects(box); });
        if (clear && plotRect_.contains(box)) return box;
    }
    return {corners.front(), size};
}

auto SmithChartWidget::legendRect() const -> QRectF
{
    const auto lines = legendLines();
    if (lines.empty()) return {};
    const QFontMetricsF metrics(smallFont());
    auto widest = 0.0;
    for (const auto& line : lines) widest = std::max(widest, metrics.horizontalAdvance(line.text));
    const QSizeF size(std::min(widest + 30.0, plotRect_.width() - 12.0),
        metrics.height() * static_cast<double>(lines.size()) + 4.0);
    std::vector<QRectF> avoid;
    const auto ends = endLabels();
    for (const auto& box : {ends.antBox, ends.radioBox}) {
        if (!box.isEmpty()) avoid.push_back(box);
    }
    return freeCorner(size, avoid);
}

void SmithChartWidget::drawTitleAndLegend(QPainter& painter)
{
    auto bold = font();
    bold.setBold(true);
    painter.setFont(bold);
    painter.setPen(palette().color(QPalette::Text));
    painter.drawText(QPointF(6, 4 + painter.fontMetrics().ascent()), title_);
    const auto lines = legendLines();
    const auto box = legendRect();
    QStringList labels;
    for (const auto& line : lines) {
        if (!line.path && !line.live) labels.push_back(line.text);
    }
    // The names the legend gives the traces (not the path), as before, for the tests.
    setProperty("legendLabels", labels);
    QStringList texts;
    for (const auto& line : lines) texts.push_back(line.text);
    setProperty("legendLines", texts);
    setProperty("legendRect", box);
    if (lines.empty()) {
        painter.setFont(font());
        return;
    }
    painter.setFont(smallFont());
    const QFontMetricsF metrics(painter.font());
    auto background = palette().color(QPalette::Base);
    background.setAlpha(200);
    painter.setPen(Qt::NoPen);
    painter.setBrush(background);
    painter.drawRoundedRect(box, 3, 3);
    auto y = box.top() + 2.0;
    for (const auto& line : lines) {
        const auto middle = y + metrics.height() / 2.0;
        const QPointF from(box.left() + 4, middle);
        const QPointF to(box.left() + 22, middle);
        if (line.path) {
            // The path's sample: its first parts' colours, end to end, with an arrowhead.
            std::vector<QColor> colors;
            for (const auto& part : path_) {
                if (!part.label.isEmpty() && part.color.isValid()
                    && std::ranges::find(colors, part.color) == colors.end())
                    colors.push_back(part.color);
                if (colors.size() == 3) break;
            }
            if (colors.empty()) colors.push_back(palette().color(QPalette::Text));
            const auto step = (to.x() - from.x()) / static_cast<double>(colors.size());
            for (std::size_t index = 0; index < colors.size(); ++index) {
                painter.setPen(QPen(colors[index], 3.0, Qt::SolidLine, Qt::FlatCap));
                painter.drawLine(QPointF(from.x() + step * static_cast<double>(index), middle),
                    QPointF(from.x() + step * static_cast<double>(index + 1), middle));
            }
            painter.setPen(QPen(colors.back(), 1.0));
            painter.setBrush(colors.back());
            painter.drawPolygon(arrowHead(to + QPointF(3, 0), QPointF(1, 0), 3.0));
            painter.setBrush(Qt::NoBrush);
        } else if (line.live) {
            painter.setPen(QPen(line.color, 1.5));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(QPointF((from.x() + to.x()) / 2.0, middle), 4, 4);
        } else {
            painter.setPen(QPen(line.color, 2, line.style));
            painter.drawLine(from, to);
        }
        painter.setPen(palette().color(QPalette::Text));
        painter.drawText(QRectF(box.left() + 28, y, box.width() - 30, metrics.height()),
            Qt::AlignLeft | Qt::AlignVCenter,
            metrics.elidedText(line.text, Qt::ElideRight, box.width() - 30));
        y += metrics.height();
    }
    painter.setFont(font());
}

auto SmithChartWidget::readoutEntries(bool hovering) const -> std::vector<ReadoutEntry>
{
    const auto several = std::ranges::count_if(traces_,
        [](const auto& trace) { return !trace.reference && !trace.measured; }) > 1;
    // The model's own trace goes unnamed while it is the only one.
    const auto label = [several](const SmithTrace& trace) {
        return several || trace.reference || trace.measured ? trace.name : QString{};
    };
    std::vector<ReadoutEntry> entries;
    if (hovering && hovered_) {
        const auto& trace = shown_[static_cast<std::size_t>(hoveredTrace_)];
        ReadoutEntry entry{label(trace), *hovered_};
        entry.note = trace.note;
        entry.warning = trace.warning;
        entries.push_back(std::move(entry));
        return entries;
    }
    // At: from every point, in range or not.
    for (auto index = 0; index < static_cast<int>(traces_.size()); ++index) {
        const auto& trace = traces_[static_cast<std::size_t>(index)];
        if (trace.measured) {
            auto delta = 0.0;
            auto covered = false;
            const auto* nearest = nearestMeasured(trace, &delta, &covered);
            if (trace.points.empty() || !std::isfinite(selectedFrequencyMHz_)) continue;
            ReadoutEntry entry{label(trace), nearest ? *nearest : SmithPoint{selectedFrequencyMHz_, {}, {}}};
            entry.measured = true;
            entry.covered = covered;
            entry.deltaMHz = delta;
            entry.note = trace.note;
            entry.warning = trace.warning;
            entries.push_back(std::move(entry));
            continue;
        }
        const auto found = std::ranges::find_if(trace.points, [this](const auto& point) {
            return nearlyEqual(point.frequencyMHz, selectedFrequencyMHz_);
        });
        const auto live = std::ranges::find_if(live_, [this, index](const auto& point) {
            return point.trace == index
                && nearlyEqual(point.point.frequencyMHz, selectedFrequencyMHz_);
        });
        if (live != live_.end() && !trace.reference) {
            entries.push_back({(several ? trace.name + QStringLiteral(" ") : QString{})
                + tr("live"), live->point});
        } else if (found != trace.points.end()) {
            entries.push_back({label(trace), *found});
        }
    }
    return entries;
}

auto SmithChartWidget::readoutLines(bool hovering) const -> QStringList
{
    const auto shownHover = hovering && hovered_.has_value();
    QStringList lines;
    for (const auto& entry : readoutEntries(shownHover)) {
        const auto prefix = entry.label.isEmpty() ? QString{} : entry.label + QStringLiteral(" · ");
        // Each entry's own frequency decides: a measured sample can be in range while At: is
        // not, and the other way round.
        const auto outside = !shownHover && !inRange(entry.point.frequencyMHz);
        if (entry.measured && !entry.covered) {
            // No sample stands for At:: no values, no marker.
            lines.push_back(prefix + tr("no measurement at %1 MHz")
                .arg(formatDecimal(selectedFrequencyMHz_)));
            if (!entry.note.isEmpty()) lines.push_back(entry.note);
            continue;
        }
        const auto offset = entry.measured
            && std::abs(entry.deltaMHz) > 1.0e-9 * std::max(1.0, std::abs(selectedFrequencyMHz_));
        lines.push_back(prefix
            + (entry.measured ? tr("measured %1 MHz").arg(formatDecimal(entry.point.frequencyMHz))
                              : tr("%1 MHz").arg(formatDecimal(entry.point.frequencyMHz)))
            + (offset ? tr(" · Δ %1").arg(formatFrequencyDelta(entry.deltaMHz)) : QString{})
            + (outside ? tr(" · outside range") : QString{}));
        if (!entry.note.isEmpty()) lines.push_back(entry.note);
        if (!entry.warning.isEmpty()) lines.push_back(entry.warning);
        const auto values = analysis::reflectionValues(entry.point.impedance, z0_);
        lines.push_back(formatImpedance(entry.point.impedance));
        if (values) {
            lines.push_back(tr("|Γ| %1 ∠ %2°").arg(formatValue(values->magnitude, 3),
                formatValue(values->angleDegrees, 1)));
            lines.push_back(tr("SWR %1 · RL %2 dB").arg(formatValue(values->swr, 2),
                formatValue(values->returnLossDb, 1)));
        }
        if (entry.point.chainLossDb)
            lines.push_back(tr("Chain loss %1 dB").arg(formatValue(*entry.point.chainLossDb, 2)));
    }
    // The selected part: what goes in on its antenna side, what comes out toward the radio, and
    // what it loses.
    if (partReadout_) {
        lines.push_back(tr("%1 · %2 → %3").arg(partReadout_->label,
                            formatImpedance(partReadout_->in), formatImpedance(partReadout_->out))
            + (partReadout_->lossDb
                    ? tr(" · loss %1 dB").arg(formatValue(*partReadout_->lossDb, 2))
                    : QString{}));
    }
    return lines;
}

auto SmithChartWidget::wrapLines(const QStringList& lines, const QFontMetricsF& metrics,
    double width) -> QStringList
{
    const auto indent = QStringLiteral("  ");
    // Cut with …; where not even one character and … fit (a very narrow width), nothing.
    const auto fitted = [&](const QString& text) {
        const auto elided = metrics.elidedText(text, Qt::ElideRight, width);
        return metrics.horizontalAdvance(elided) <= width ? elided : QString{};
    };
    QStringList wrapped;
    for (const auto& line : lines) {
        auto rest = line;
        // Where the text proper starts: after the indent on a continuation. Split points are
        // only looked for after it, and every pass takes at least one character from after
        // it, so the loop ends.
        qsizetype start = 0;
        while (metrics.horizontalAdvance(rest) > width) {
            // The last space after the indent that leaves a fitting start.
            qsizetype cut = -1;
            for (auto at = rest.lastIndexOf(QLatin1Char(' ')); at > start;
                 at = rest.lastIndexOf(QLatin1Char(' '), at - 1)) {
                if (metrics.horizontalAdvance(rest.left(at)) <= width) {
                    cut = at;
                    break;
                }
            }
            if (cut < 0) {
                // No space fits: the first word alone is too wide, so it is cut with ….
                const auto space = rest.indexOf(QLatin1Char(' '), start);
                const auto word = space < 0 ? rest : rest.left(space);
                wrapped.push_back(fitted(word));
                if (space < 0) {
                    rest.clear();
                    break;
                }
                cut = space;
            } else {
                wrapped.push_back(rest.left(cut));
            }
            // The next line starts at the next word: the spaces between are dropped.
            auto next = cut + 1;
            while (next < rest.size() && rest[next] == QLatin1Char(' ')) ++next;
            rest = indent + rest.mid(next);
            start = indent.size();
        }
        // A continuation of nothing but spaces adds no line.
        if (start == 0 || !rest.trimmed().isEmpty())
            wrapped.push_back(fitted(rest));
    }
    return wrapped;
}

void SmithChartWidget::drawReadout(QPainter& painter)
{
    const auto lines = readoutLines(true);
    setProperty("readout", lines.join(QLatin1Char('\n')));
    setProperty("readoutRect", readoutRect_);
    setProperty("plotRect", plotRect_);
    if (lines.isEmpty() || readoutRect_.isEmpty()) return;
    painter.setFont(smallFont());
    const QFontMetricsF metrics(painter.font());
    // Wrapped to the room kept for it, never past it.
    auto shown = wrapLines(lines, metrics, readoutRect_.width() - 10.0);
    if (shown.size() > readoutRows_) shown = shown.mid(0, readoutRows_);
    QRectF box = readoutRect_;
    box.setHeight(metrics.height() * shown.size() + 6.0);
    auto background = palette().color(QPalette::Base);
    background.setAlpha(215);
    painter.setPen(Qt::NoPen);
    painter.setBrush(background);
    painter.drawRoundedRect(box, 3, 3);
    painter.setPen(palette().color(QPalette::Text));
    auto y = box.top() + 3 + metrics.ascent();
    for (const auto& line : shown) {
        painter.drawText(QPointF(box.left() + 5, y), line);
        y += metrics.height();
    }
    QVariantList drawn;
    for (const auto& line : shown) drawn.push_back(metrics.horizontalAdvance(line) + 10.0);
    setProperty("readoutLineWidths", drawn);
    setProperty("readoutDrawnRect", box);
    painter.setFont(font());
}

void SmithChartWidget::drawNote(QPainter& painter, int clipped)
{
    const auto hasModelPoints = [](const std::vector<SmithTrace>& traces) {
        return std::ranges::any_of(traces, [](const auto& trace) {
            return !trace.reference && !trace.measured && !trace.points.empty();
        });
    };
    QString note;
    if (!hasModelPoints(traces_) && live_.empty()) note = tr("No feedpoint results to show.");
    else if (!hasModelPoints(shown_) && shownLive_.empty())
        note = tr("No solved frequencies in this range.");
    else if (clipped > 0)
        note = tr("%n point(s) with |Γ| > 1 (negative R) drawn on the rim", nullptr, clipped);
    setProperty("note", note);
    if (note.isEmpty()) return;
    painter.setFont(smallFont());
    auto color = palette().color(QPalette::Text);
    color.setAlpha(170);
    painter.setPen(color);
    painter.drawText(QRectF(6, height() - painter.fontMetrics().height() - 4, width() - 12,
        painter.fontMetrics().height()), Qt::AlignLeft | Qt::AlignVCenter, note);
    painter.setFont(font());
}

// The model or live point in range nearest a position, within reach of the pointer, and on
// hover the measured file's too; the overlay is never picked.
auto SmithChartWidget::nearestPoint(QPointF position, bool hovering) -> std::optional<SmithPoint>
{
    layoutChart();
    auto best = HitRadius * HitRadius;
    std::optional<SmithPoint> found;
    const auto consider = [&](const SmithPoint& point, int trace) {
        const auto at = place(point);
        if (!at) return;
        const auto offset = *at - position;
        const auto distance = offset.x() * offset.x() + offset.y() * offset.y();
        if (distance > best) return;
        best = distance;
        found = point;
        hitTrace_ = trace;
    };
    for (auto index = 0; index < static_cast<int>(shown_.size()); ++index) {
        const auto& trace = shown_[static_cast<std::size_t>(index)];
        if (trace.reference || (trace.measured && !hovering)) continue;
        for (const auto& point : trace.points) consider(point, index);
    }
    for (const auto& live : shownLive_) consider(live.point, live.trace);
    return found;
}

void SmithChartWidget::setProperties()
{
    auto traces = 0;
    auto references = 0;
    auto points = 0;
    auto measured = 0;
    auto measuredBreaks = 0;
    QVariantList positions;
    layoutChart();
    for (const auto& trace : shown_) {
        if (trace.reference) {
            references += trace.points.empty() ? 0 : 1;
            continue;
        }
        if (trace.measured) {
            measured += static_cast<int>(trace.points.size());
            measuredBreaks += static_cast<int>(std::ranges::count_if(trace.points,
                &SmithPoint::breakBefore));
            continue;
        }
        ++traces;
        points += static_cast<int>(trace.points.size());
        for (const auto& point : trace.points) {
            if (const auto at = place(point)) positions.push_back(*at);
        }
    }
    setProperty("traceCount", traces);
    setProperty("referenceTraceCount", references);
    setProperty("pointCount", points);
    setProperty("measuredPointCount", measured);
    setProperty("measuredBreakCount", measuredBreaks);
    setProperty("pointPositions", positions);
    setProperty("chartRadius", radius_ * view_.scale);
    // Where Γ = 0 is on screen: the middle of the chart's own area, beside the readout's.
    setProperty("chartCentre", toScreen({}));
    setProperty("plotRect", plotRect_);
    setProperty("readoutRect", readoutRect_);
    setProperty("zoomScale", view_.scale);
    setProperty("viewCenter", QPointF(view_.center.real(), view_.center.imag()));
    setProperty("viewFitted", analysis::sameSmithView(view_, fittedView()));
    setProperty("title", title_);
}

}
