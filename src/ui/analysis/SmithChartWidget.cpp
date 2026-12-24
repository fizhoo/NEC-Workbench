#include "ui/analysis/SmithChartWidget.h"

#include "analysis/FrequencyComparison.h"
#include "ui/DisplayFormat.h"

#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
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
// The zoom of one wheel notch.
constexpr auto WheelZoom = 1.25;
constexpr std::array GridResistances{0.2, 0.5, 1.0, 2.0, 5.0};
constexpr std::array GridReactances{0.2, 0.5, 1.0, 2.0, 5.0};

auto formatValue(double value, int decimals) -> QString
{
    if (std::isinf(value)) return value > 0 ? QStringLiteral("∞") : QStringLiteral("−∞");
    if (!std::isfinite(value)) return QStringLiteral("—");
    return QString::number(value, 'f', decimals);
}

auto formatImpedance(std::complex<double> impedance) -> QString
{
    return QObject::tr("%1 %2 j%3 Ω").arg(formatValue(impedance.real(), 1),
        impedance.imag() < 0.0 ? QStringLiteral("−") : QStringLiteral("+"),
        formatValue(std::abs(impedance.imag()), 1));
}

}

SmithChartWidget::SmithChartWidget(QWidget* parent)
    : QWidget(parent)
    , selectedFrequencyMHz_(std::numeric_limits<double>::quiet_NaN())
{
    setMinimumSize(240, 240);
    setMouseTracking(true);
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

void SmithChartWidget::setPath(std::vector<SmithPathPart> path)
{
    path_ = std::move(path);
    update();
}

void SmithChartWidget::setPathDraggedCallback(
    std::function<void(int, std::optional<std::complex<double>>, ChainEditStage)> callback)
{
    pathDragged_ = std::move(callback);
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
    const auto image = grab();
    live_ = std::move(live);
    shownLive_ = std::move(shownLive);
    hovered_ = hovered;
    fitted_ = fitted;
    update();
    return image;
}

void SmithChartWidget::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), palette().color(QPalette::Base));
    setProperties();
    endLabels_.clear();
    endLabelPositions_.clear();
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
    drawTitleAndLegend(painter);
    drawReadout(painter);
    drawNote(painter, clipped);
    setProperty("rimClippedCount", clipped);
}

void SmithChartWidget::mouseMoveEvent(QMouseEvent* event)
{
    // The release went elsewhere, as when the grab was lost.
    if (pressedHandle_ && !(event->buttons() & Qt::LeftButton)) {
        cancelPress();
        return;
    }
    if (pressedHandle_ && !dragPart_) {
        const auto moved = event->position() - pressedHandle_->second;
        if (moved.manhattanLength() < QApplication::startDragDistance()) return;
        // Far enough: the drag starts.
        dragPart_ = pressedHandle_->first;
    }
    if (dragPart_) {
        if (pathDragged_) pathDragged_(*dragPart_, dragTarget(event->position()), ChainEditStage::Moving);
        return;
    }
    if (pathHandleAt(event->position())) setCursor(Qt::OpenHandCursor);
    else if (!panFrom_) unsetCursor();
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
    if (!hovered_) return;
    hovered_.reset();
    update();
}

void SmithChartWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) return;
    // A matching part's end is pressed, and dragged once the pointer moves far enough; a point
    // within reach selects its frequency; anywhere else starts a pan.
    if (const auto part = pathHandleAt(event->position())) {
        pressedHandle_ = std::pair{*part, event->position()};
        const auto& impedances = path_[static_cast<std::size_t>(*part)].impedances;
        grip_ = place({0.0, impedances.back(), std::nullopt}).value_or(event->position())
            - event->position();
        setCursor(Qt::ClosedHandCursor);
        qApp->installEventFilter(this);
        return;
    }
    if (const auto hit = nearestPoint(event->position(), false)) {
        if (activated_) activated_(hit->frequencyMHz);
        return;
    }
    panFrom_ = event->position();
    setCursor(Qt::ClosedHandCursor);
}

void SmithChartWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && pressedHandle_) {
        // A click without a drag leaves the part as it is.
        const auto target = dragTarget(event->position());
        const auto part = endPress();
        if (!part) return;
        if (pathDragged_) pathDragged_(*part, target, ChainEditStage::Done);
        return;
    }
    if (event->button() != Qt::LeftButton || !panFrom_) return;
    panFrom_.reset();
    unsetCursor();
}

auto SmithChartWidget::endPress() -> std::optional<int>
{
    qApp->removeEventFilter(this);
    pressedHandle_.reset();
    unsetCursor();
    return std::exchange(dragPart_, std::nullopt);
}

void SmithChartWidget::cancelPress()
{
    if (const auto part = endPress(); part && pathDragged_)
        pathDragged_(*part, std::nullopt, ChainEditStage::Cancelled);
}

auto SmithChartWidget::dragTarget(QPointF position) const -> std::optional<std::complex<double>>
{
    if (!pressedHandle_) return std::nullopt;
    // Back at the press, the part is as it was, whatever the inverse of its value would give.
    if ((position - pressedHandle_->second).manhattanLength() < QApplication::startDragDistance())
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
    // Room outside the rim for the reactance labels; the chart takes the rest.
    const auto margin = fontMetrics().height() * 1.6;
    radius_ = std::max(10.0, std::min(width(), height()) / 2.0 - margin);
    center_ = QPointF(width() / 2.0, height() / 2.0);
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
        if (!QRectF(rect()).contains(box)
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
    const QColor color(35, 150, 85);
    painter.setPen(QPen(color, 1.5, Qt::DashLine));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(centre, radius, radius);
    painter.setFont(smallFont());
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

// A trace with one drawable point has no line: it gets a marker of its own, a dot for the
// model, a hollow diamond for the overlay and a filled one for the measured file.
void SmithChartWidget::drawLonePoints(QPainter& painter)
{
    auto model = 0;
    auto reference = 0;
    auto measured = 0;
    for (const auto& trace : shown_) {
        std::optional<QPointF> lone;
        auto drawable = 0;
        for (const auto& point : trace.points) {
            if (const auto at = place(point)) {
                lone = at;
                if (++drawable > 1) break;
            }
        }
        if (drawable != 1) continue;
        const auto at = *lone;
        if (trace.reference || trace.measured) {
            auto color = trace.color;
            if (trace.reference) color.setAlpha(170);
            painter.setPen(trace.reference ? QPen(color, 2)
                                           : QPen(palette().color(QPalette::Base), 1.5));
            painter.setBrush(trace.reference ? QBrush(Qt::NoBrush) : QBrush(color));
            painter.drawPolygon(QPolygonF{at + QPointF(0, -6.5), at + QPointF(6.5, 0),
                at + QPointF(0, 6.5), at + QPointF(-6.5, 0)});
            ++(trace.reference ? reference : measured);
            continue;
        }
        painter.setPen(QPen(palette().color(QPalette::Base), 1.5));
        painter.setBrush(trace.color);
        painter.drawEllipse(at, 5.0, 5.0);
        ++model;
    }
    setProperty("loneMarkerCount", model);
    setProperty("loneReferenceMarkerCount", reference);
    setProperty("loneMeasuredMarkerCount", measured);
}

// The measured point nearest the selected frequency, which At: never lands on exactly, from
// the whole file: the readout follows At: outside the range too.
auto SmithChartWidget::nearestMeasured(const SmithTrace& trace) const -> const SmithPoint*
{
    if (!trace.measured || trace.points.empty() || !std::isfinite(selectedFrequencyMHz_))
        return nullptr;
    // The points ascend: the nearest is the first at or above At:, or the one before it.
    const auto above = std::ranges::lower_bound(trace.points, selectedFrequencyMHz_, {},
        &SmithPoint::frequencyMHz);
    if (above == trace.points.begin()) return &*above;
    const auto below = std::prev(above);
    if (above == trace.points.end()
        || selectedFrequencyMHz_ - below->frequencyMHz <= above->frequencyMHz - selectedFrequencyMHz_)
        return &*below;
    return &*above;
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

// The chain at At:, part by part, the matching parts in an accent colour with their number
// and a handle at their end.
void SmithChartWidget::drawPath(QPainter& painter)
{
    QVariantList handles;
    QVariantList selected;
    auto parts = 0;
    const QColor accent(0xd9, 0x6c, 0x00);
    auto passive = palette().color(QPalette::Text);
    passive.setAlpha(150);
    for (std::size_t index = 0; index < path_.size(); ++index) {
        const auto& part = path_[index];
        QPolygonF line;
        for (const auto impedance : part.impedances) {
            if (const auto at = place({0.0, impedance, std::nullopt})) line.push_back(*at);
        }
        if (line.size() < 2) continue;
        ++parts;
        const auto color = part.draggable ? accent : passive;
        painter.setBrush(Qt::NoBrush);
        // The selected part, or the main line's slices, heavier inside a ring in the base colour,
        // so the emphasis does not rest on colour alone.
        if (part.selected) {
            selected.push_back(static_cast<int>(index));
            painter.setPen(QPen(palette().color(QPalette::Base), 6.5, Qt::SolidLine, Qt::RoundCap));
            painter.drawPolyline(line);
        }
        const auto width = (part.draggable ? 2.5 : 1.5) + (part.selected ? 1.5 : 0.0);
        painter.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap));
        painter.drawPolyline(line);
        if (!part.label.isEmpty()) {
            painter.setFont(smallFont());
            painter.setPen(color);
            const auto middle = line[line.size() / 2];
            painter.drawText(QRectF(middle + QPointF(4, -16), QSizeF(40, 14)),
                Qt::AlignLeft | Qt::AlignVCenter, part.label);
            painter.setFont(font());
        }
        if (!part.draggable) continue;
        painter.setPen(QPen(accent, 2));
        painter.setBrush(palette().color(QPalette::Base));
        painter.drawEllipse(line.back(), 5.0, 5.0);
        handles.push_back(line.back());
    }
    setProperty("pathPartCount", parts);
    setProperty("pathHandlePositions", handles);
    setProperty("pathSelectedParts", selected);
    QStringList labels;
    for (const auto& part : path_) labels.push_back(part.label);
    setProperty("pathLabels", labels);
}

auto SmithChartWidget::pathHandleAt(QPointF position) -> std::optional<int>
{
    if (!pathDragged_) return std::nullopt;
    layoutChart();
    std::optional<int> found;
    auto best = HitRadius * HitRadius;
    for (std::size_t index = 0; index < path_.size(); ++index) {
        const auto& part = path_[index];
        if (!part.draggable || part.impedances.empty()) continue;
        const auto at = place({0.0, part.impedances.back(), std::nullopt});
        if (!at) continue;
        const auto offset = *at - position;
        const auto distance = offset.x() * offset.x() + offset.y() * offset.y();
        if (distance > best) continue;
        best = distance;
        found = static_cast<int>(index);
    }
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

void SmithChartWidget::drawTitleAndLegend(QPainter& painter)
{
    auto bold = font();
    bold.setBold(true);
    painter.setFont(bold);
    painter.setPen(palette().color(QPalette::Text));
    const auto lineHeight = painter.fontMetrics().height();
    painter.drawText(QPointF(6, 4 + painter.fontMetrics().ascent()), title_);
    painter.setFont(smallFont());
    const auto smallHeight = painter.fontMetrics().height();
    auto y = 6.0 + lineHeight;
    QStringList labels;
    const auto legend = traces_.size() > 1;
    for (const auto& trace : traces_) {
        if (!legend) break;
        auto color = trace.color;
        if (trace.reference) color.setAlpha(105);
        painter.setPen(QPen(color, 2,
            trace.reference ? Qt::DashLine : trace.measured ? Qt::DashDotLine : Qt::SolidLine));
        painter.drawLine(QPointF(8, y + smallHeight / 2.0), QPointF(24, y + smallHeight / 2.0));
        painter.setPen(palette().color(QPalette::Text));
        painter.drawText(QPointF(28, y + painter.fontMetrics().ascent()), trace.name);
        labels.push_back(trace.name);
        y += smallHeight;
    }
    if (!shownLive_.empty()) {
        painter.setPen(QPen(palette().color(QPalette::Text), 1.5));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(QPointF(16, y + smallHeight / 2.0), 4, 4);
        painter.drawText(QPointF(28, y + painter.fontMetrics().ascent()), tr("live"));
    }
    setProperty("legendLabels", labels);
    painter.setFont(font());
}

auto SmithChartWidget::readoutEntries() const -> std::vector<ReadoutEntry>
{
    const auto several = std::ranges::count_if(traces_,
        [](const auto& trace) { return !trace.reference && !trace.measured; }) > 1;
    // The model's own trace goes unnamed while it is the only one.
    const auto label = [several](const SmithTrace& trace) {
        return several || trace.reference || trace.measured ? trace.name : QString{};
    };
    std::vector<ReadoutEntry> entries;
    if (hovered_) {
        entries.push_back({label(shown_[static_cast<std::size_t>(hoveredTrace_)]), *hovered_});
        return entries;
    }
    // At: from every point, in range or not.
    for (auto index = 0; index < static_cast<int>(traces_.size()); ++index) {
        const auto& trace = traces_[static_cast<std::size_t>(index)];
        if (trace.measured) {
            if (const auto* nearest = nearestMeasured(trace))
                entries.push_back({label(trace), *nearest});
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

void SmithChartWidget::drawReadout(QPainter& painter)
{
    const auto outside = !hovered_ && std::isfinite(selectedFrequencyMHz_)
        && !inRange(selectedFrequencyMHz_);
    QStringList lines;
    for (const auto& entry : readoutEntries()) {
        const auto values = analysis::reflectionValues(entry.point.impedance, z0_);
        lines.push_back((entry.label.isEmpty() ? QString{} : entry.label + QStringLiteral(" · "))
            + tr("%1 MHz").arg(formatDecimal(entry.point.frequencyMHz))
            + (outside ? tr(" · outside range") : QString{}));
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
    setProperty("readout", lines.join(QLatin1Char('\n')));
    if (lines.isEmpty()) return;
    painter.setFont(smallFont());
    const auto metrics = painter.fontMetrics();
    auto widest = 0;
    for (const auto& line : lines) widest = std::max(widest, metrics.horizontalAdvance(line));
    const QRectF box(width() - widest - 14, 4, widest + 10, metrics.height() * lines.size() + 6);
    auto background = palette().color(QPalette::Base);
    background.setAlpha(215);
    painter.setPen(Qt::NoPen);
    painter.setBrush(background);
    painter.drawRoundedRect(box, 3, 3);
    painter.setPen(palette().color(QPalette::Text));
    auto y = box.top() + 3 + metrics.ascent();
    for (const auto& line : lines) {
        painter.drawText(QPointF(box.left() + 5, y), line);
        y += metrics.height();
    }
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
    QVariantList positions;
    layoutChart();
    for (const auto& trace : shown_) {
        if (trace.reference) {
            references += trace.points.empty() ? 0 : 1;
            continue;
        }
        if (trace.measured) {
            measured += static_cast<int>(trace.points.size());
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
    setProperty("pointPositions", positions);
    setProperty("chartRadius", radius_ * view_.scale);
    setProperty("zoomScale", view_.scale);
    setProperty("viewCenter", QPointF(view_.center.real(), view_.center.imag()));
    setProperty("viewFitted", analysis::sameSmithView(view_, fittedView()));
    setProperty("title", title_);
}

}
