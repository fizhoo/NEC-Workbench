#include "ui/analysis/SmithChartView.h"

#include "analysis/FrequencyComparison.h"
#include "analysis/HistoricalOverlayCompatibility.h"
#include "analysis/SmithChart.h"
#include "ui/DisplayFormat.h"

#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSettings>
#include <QTextStream>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <map>
#include <numbers>
#include <optional>
#include <utility>

namespace necwb::ui {

struct SmithPoint {
    double frequencyMHz{};
    std::complex<double> impedance;
};

struct SmithTrace {
    QString name;
    QColor color;
    std::vector<SmithPoint> points;
    bool reference{};
    // The measured .s1p file: read out on hover and at the nearest point to At:, never
    // selected, since its frequencies are not the model's.
    bool measured{};
};

struct SmithLivePoint {
    int trace{};
    SmithPoint point;
};

namespace {

constexpr auto HitRadius = 12.0;
constexpr std::array GridResistances{0.2, 0.5, 1.0, 2.0, 5.0};
constexpr std::array GridReactances{0.2, 0.5, 1.0, 2.0, 5.0};
const auto SwrCircleKey = QStringLiteral("results/smithSwrCircle");

auto sourceName(int tag, int segment) -> QString
{
    return QObject::tr("W%1:S%2").arg(tag).arg(segment);
}

// Distinct hues, so several feedpoints stay apart on one chart; the first is the theme's.
auto traceColor(const QPalette& palette, int index) -> QColor
{
    static const std::array others{QColor(220, 50, 45), QColor(35, 150, 85),
        QColor(135, 75, 180), QColor(230, 130, 20)};
    if (index == 0) return palette.color(QPalette::Highlight);
    return others[static_cast<std::size_t>(index - 1) % others.size()];
}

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

// Draws the chart, its traces and the readout; hit-tests hover and clicks.
class SmithChartWidget final : public QWidget {
public:
    explicit SmithChartWidget(QWidget* parent = nullptr)
        : QWidget(parent)
    {
        setMinimumSize(240, 240);
        setMouseTracking(true);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }

    void setTraces(std::vector<SmithTrace> traces, std::vector<SmithLivePoint> live,
        double referenceImpedanceOhms)
    {
        traces_ = std::move(traces);
        live_ = std::move(live);
        z0_ = referenceImpedanceOhms;
        title_ = tr("Smith · Z0 %1").arg(formatReferenceImpedance(z0_));
        hovered_.reset();
        setProperties();
        update();
    }

    void setSelectedFrequency(double frequencyMHz)
    {
        selectedFrequencyMHz_ = frequencyMHz;
        setProperty("selectedFrequencyMHz", frequencyMHz);
        update();
    }

    void setSwrCircle(double swr)
    {
        swrCircle_ = swr;
        setProperty("swrCircle", swr);
        update();
    }

    void setFrequencyActivatedCallback(std::function<void(double)> callback)
    {
        activated_ = std::move(callback);
    }

    // The chart as exported: the last full run, without the live points or the pointer.
    [[nodiscard]] auto exportImage() -> QPixmap
    {
        auto live = std::exchange(live_, {});
        auto hovered = std::exchange(hovered_, std::nullopt);
        const auto image = grab();
        live_ = std::move(live);
        hovered_ = hovered;
        update();
        return image;
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), palette().color(QPalette::Base));
        setProperties();
        drawGrid(painter);
        if (swrCircle_ > 1.0) drawSwrCircle(painter);
        auto clipped = 0;
        // The overlay underneath, then the measured file, then the model on top.
        for (const auto& trace : traces_) {
            if (trace.reference) clipped += drawTrace(painter, trace);
        }
        for (const auto& trace : traces_) {
            if (trace.measured) clipped += drawTrace(painter, trace);
        }
        for (const auto& trace : traces_) {
            if (!trace.reference && !trace.measured) clipped += drawTrace(painter, trace);
        }
        drawLonePoints(painter);
        drawSelectedMarkers(painter);
        drawMeasuredMarker(painter);
        drawLivePoints(painter);
        drawHovered(painter);
        drawTitleAndLegend(painter);
        drawReadout(painter);
        drawNote(painter, clipped);
        setProperty("rimClippedCount", clipped);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        const auto hit = nearestPoint(event->position(), true);
        if (hit.has_value() != hovered_.has_value()
            || (hit && (hit->frequencyMHz != hovered_->frequencyMHz
                || hit->impedance != hovered_->impedance))) {
            hovered_ = hit ? std::optional{*hit} : std::nullopt;
            hoveredTrace_ = hit ? hitTrace_ : -1;
            update();
        }
    }

    void leaveEvent(QEvent*) override
    {
        if (!hovered_) return;
        hovered_.reset();
        update();
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() != Qt::LeftButton) return;
        if (const auto hit = nearestPoint(event->position(), false); hit && activated_)
            activated_(hit->frequencyMHz);
    }

private:
    void layoutChart()
    {
        // Room outside the rim for the reactance labels; the chart takes the rest.
        const auto margin = fontMetrics().height() * 1.6;
        radius_ = std::max(10.0, std::min(width(), height()) / 2.0 - margin);
        center_ = QPointF(width() / 2.0, height() / 2.0);
    }

    [[nodiscard]] auto toScreen(std::complex<double> reflection) const -> QPointF
    {
        return {center_.x() + reflection.real() * radius_,
            center_.y() - reflection.imag() * radius_};
    }

    // A point's place on the chart; a reflection beyond the rim (a negative resistance) is
    // pulled in to the rim and flagged.
    [[nodiscard]] auto place(const SmithPoint& point, bool* outside = nullptr) const
        -> std::optional<QPointF>
    {
        auto reflection = analysis::reflectionCoefficient(point.impedance, z0_);
        if (!reflection || !std::isfinite(reflection->real())
            || !std::isfinite(reflection->imag())) return std::nullopt;
        const auto magnitude = std::abs(*reflection);
        if (outside) *outside = magnitude > 1.0;
        if (magnitude > 1.0) *reflection /= magnitude;
        return toScreen(*reflection);
    }

    [[nodiscard]] auto circleRect(const analysis::SmithCircle& circle) const -> QRectF
    {
        const auto centre = toScreen({circle.centerReal, circle.centerImaginary});
        const auto radius = circle.radius * radius_;
        return {centre.x() - radius, centre.y() - radius, 2 * radius, 2 * radius};
    }

    [[nodiscard]] auto smallFont() const -> QFont
    {
        auto small = font();
        small.setPointSizeF(small.pointSizeF() * 0.8);
        return small;
    }

    void drawGrid(QPainter& painter)
    {
        auto gridColor = palette().color(QPalette::Mid);
        auto labelColor = palette().color(QPalette::Text);
        labelColor.setAlpha(130);
        const QRectF unit(center_.x() - radius_, center_.y() - radius_, 2 * radius_, 2 * radius_);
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
        for (const auto r : GridResistances) {
            // Just above the real axis, left of where the circle crosses it.
            const auto at = toScreen({(r - 1.0) / (r + 1.0), 0.0});
            const auto text = formatAxisTick(r, 0.1);
            painter.drawText(QPointF(at.x() - metrics.horizontalAdvance(text) - 2,
                at.y() - 3), text);
        }
        for (const auto x : GridReactances) {
            for (const auto sign : {1.0, -1.0}) {
                // Outside the rim where the arc meets it.
                const auto reflection = *analysis::reflectionCoefficient({0.0, sign * x}, 1.0);
                const auto direction = reflection / std::abs(reflection);
                const auto text = (sign > 0 ? QStringLiteral("+j") : QStringLiteral("−j"))
                    + formatAxisTick(x, 0.1);
                const auto anchor = toScreen(direction * (1.0 + metrics.height() * 0.7 / radius_));
                const QRectF box(anchor.x() - metrics.horizontalAdvance(text) / 2.0 - 1,
                    anchor.y() - metrics.height() / 2.0, metrics.horizontalAdvance(text) + 2,
                    metrics.height());
                painter.drawText(box, Qt::AlignCenter, text);
            }
        }
        painter.setFont(font());
    }

    void drawSwrCircle(QPainter& painter)
    {
        const auto radius = analysis::reflectionMagnitudeForSwr(swrCircle_) * radius_;
        const QColor color(35, 150, 85);
        painter.setPen(QPen(color, 1.5, Qt::DashLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(center_, radius, radius);
        painter.setFont(smallFont());
        painter.drawText(QRectF(center_.x() - 60, center_.y() - radius - painter.fontMetrics().height(),
            120, painter.fontMetrics().height()), Qt::AlignHCenter | Qt::AlignBottom,
            tr("SWR %1").arg(formatAxisTick(swrCircle_, 0.1)));
        painter.setFont(font());
    }

    // Returns how many points were pulled in to the rim.
    auto drawTrace(QPainter& painter, const SmithTrace& trace) -> int
    {
        auto clipped = 0;
        QPainterPath path;
        auto started = false;
        std::vector<QPointF> placed;
        auto color = trace.color;
        if (trace.reference) color.setAlpha(105);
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
                const auto out = *at - center_;
                const auto length = std::hypot(out.x(), out.y());
                const auto unit = length > 0 ? out / length : QPointF(1, 0);
                const QPointF normal(-unit.y(), unit.x());
                painter.drawPolygon(QPolygonF{*at + unit * 12, *at + unit * 3 + normal * 5,
                    *at + unit * 3 - normal * 5});
            }
        }
        painter.setPen(QPen(color, trace.reference ? 1.5 : 2.0, lineStyle(trace)));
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
    void drawEnds(QPainter& painter, const SmithTrace& trace, const std::vector<QPointF>& placed)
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
        auto textColor = trace.color.darker(115);
        painter.setPen(textColor);
        const auto label = [&](const QPointF& at, double frequency) {
            painter.drawText(at + QPointF(7, -6), formatDecimal(frequency));
        };
        label(first, trace.points.front().frequencyMHz);
        label(last, trace.points.back().frequencyMHz);
        painter.setFont(font());
    }

    [[nodiscard]] static auto lineStyle(const SmithTrace& trace) -> Qt::PenStyle
    {
        return trace.reference ? Qt::DashLine : trace.measured ? Qt::DashDotLine : Qt::SolidLine;
    }

    // A trace with one drawable point has no line: it gets a marker of its own, a dot for the
    // model, a hollow diamond for the overlay and a filled one for the measured file.
    void drawLonePoints(QPainter& painter)
    {
        auto model = 0;
        auto reference = 0;
        auto measured = 0;
        for (const auto& trace : traces_) {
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

    // The measured point nearest the selected frequency, which At: never lands on exactly.
    [[nodiscard]] auto nearestMeasured(const SmithTrace& trace) const -> const SmithPoint*
    {
        if (!trace.measured || trace.points.empty() || !std::isfinite(selectedFrequencyMHz_))
            return nullptr;
        return &*std::ranges::min_element(trace.points, {}, [this](const auto& point) {
            return std::abs(point.frequencyMHz - selectedFrequencyMHz_);
        });
    }

    // A diamond ring at the measured point nearest At:.
    void drawMeasuredMarker(QPainter& painter)
    {
        auto frequency = std::numeric_limits<double>::quiet_NaN();
        for (const auto& trace : traces_) {
            const auto* nearest = nearestMeasured(trace);
            const auto at = nearest ? place(*nearest) : std::nullopt;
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

    void drawSelectedMarkers(QPainter& painter)
    {
        auto count = 0;
        QPointF first;
        for (const auto& trace : traces_) {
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

    void drawLivePoints(QPainter& painter)
    {
        auto count = 0;
        for (const auto& live : live_) {
            const auto at = place(live.point);
            if (!at) continue;
            painter.setPen(QPen(traces_[static_cast<std::size_t>(live.trace)].color, 2));
            painter.setBrush(palette().color(QPalette::Base));
            painter.drawEllipse(*at, 5.5, 5.5);
            ++count;
        }
        setProperty("liveMarkerCount", count);
    }

    void drawHovered(QPainter& painter)
    {
        if (!hovered_) return;
        const auto at = place(*hovered_);
        if (!at) return;
        painter.setPen(QPen(palette().color(QPalette::Text), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(*at, 6.0, 6.0);
    }

    void drawTitleAndLegend(QPainter& painter)
    {
        auto bold = font();
        bold.setBold(true);
        painter.setFont(bold);
        painter.setPen(palette().color(QPalette::Text));
        const auto lineHeight = painter.fontMetrics().height();
        painter.drawText(QPointF(6, 4 + painter.fontMetrics().ascent()), title_);
        setProperty("title", title_);
        painter.setFont(smallFont());
        const auto smallHeight = painter.fontMetrics().height();
        auto y = 6.0 + lineHeight;
        QStringList labels;
        const auto legend = traces_.size() > 1;
        for (const auto& trace : traces_) {
            if (!legend) break;
            auto color = trace.color;
            if (trace.reference) color.setAlpha(105);
            painter.setPen(QPen(color, 2, lineStyle(trace)));
            painter.drawLine(QPointF(8, y + smallHeight / 2.0), QPointF(24, y + smallHeight / 2.0));
            painter.setPen(palette().color(QPalette::Text));
            painter.drawText(QPointF(28, y + painter.fontMetrics().ascent()), trace.name);
            labels.push_back(trace.name);
            y += smallHeight;
        }
        if (!live_.empty()) {
            painter.setPen(QPen(palette().color(QPalette::Text), 1.5));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(QPointF(16, y + smallHeight / 2.0), 4, 4);
            painter.drawText(QPointF(28, y + painter.fontMetrics().ascent()), tr("live"));
        }
        setProperty("legendLabels", labels);
        painter.setFont(font());
    }

    struct ReadoutEntry {
        QString label;
        SmithPoint point;
    };

    [[nodiscard]] auto readoutEntries() const -> std::vector<ReadoutEntry>
    {
        const auto several = std::ranges::count_if(traces_,
            [](const auto& trace) { return !trace.reference && !trace.measured; }) > 1;
        // The model's own trace goes unnamed while it is the only one.
        const auto label = [several](const SmithTrace& trace) {
            return several || trace.reference || trace.measured ? trace.name : QString{};
        };
        std::vector<ReadoutEntry> entries;
        if (hovered_) {
            entries.push_back({label(traces_[static_cast<std::size_t>(hoveredTrace_)]), *hovered_});
            return entries;
        }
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

    void drawReadout(QPainter& painter)
    {
        QStringList lines;
        for (const auto& entry : readoutEntries()) {
            const auto values = analysis::reflectionValues(entry.point.impedance, z0_);
            lines.push_back((entry.label.isEmpty() ? QString{} : entry.label + QStringLiteral(" · "))
                + tr("%1 MHz").arg(formatDecimal(entry.point.frequencyMHz)));
            lines.push_back(formatImpedance(entry.point.impedance));
            if (values) {
                lines.push_back(tr("|Γ| %1 ∠ %2°").arg(formatValue(values->magnitude, 3),
                    formatValue(values->angleDegrees, 1)));
                lines.push_back(tr("SWR %1 · RL %2 dB").arg(formatValue(values->swr, 2),
                    formatValue(values->returnLossDb, 1)));
            }
        }
        setProperty("readout", lines.join(QLatin1Char('\n')));
        if (lines.isEmpty()) return;
        painter.setFont(smallFont());
        const auto metrics = painter.fontMetrics();
        auto widest = 0;
        for (const auto& line : lines) widest = std::max(widest, metrics.horizontalAdvance(line));
        const QRectF box(width() - widest - 14, 4, widest + 10,
            metrics.height() * lines.size() + 6);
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

    void drawNote(QPainter& painter, int clipped)
    {
        QString note;
        const auto empty = std::ranges::none_of(traces_, [](const auto& trace) {
            return !trace.reference && !trace.measured && !trace.points.empty();
        });
        if (empty && live_.empty()) note = tr("No feedpoint results to show.");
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

    // The model or live point nearest a position, within reach of the pointer, and on hover
    // the measured file's too; the overlay is never picked.
    [[nodiscard]] auto nearestPoint(QPointF position, bool hovering) -> std::optional<SmithPoint>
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
        for (auto index = 0; index < static_cast<int>(traces_.size()); ++index) {
            const auto& trace = traces_[static_cast<std::size_t>(index)];
            if (trace.reference || (trace.measured && !hovering)) continue;
            for (const auto& point : trace.points) consider(point, index);
        }
        for (const auto& live : live_) consider(live.point, live.trace);
        return found;
    }

    void setProperties()
    {
        auto traces = 0;
        auto references = 0;
        auto points = 0;
        auto measured = 0;
        QVariantList positions;
        layoutChart();
        for (const auto& trace : traces_) {
            if (trace.reference) {
                ++references;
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
        setProperty("chartRadius", radius_);
        setProperty("title", title_);
    }

    std::vector<SmithTrace> traces_;
    std::vector<SmithLivePoint> live_;
    double z0_{50.0};
    double selectedFrequencyMHz_{std::numeric_limits<double>::quiet_NaN()};
    double swrCircle_{2.0};
    QString title_;
    QPointF center_;
    double radius_{100.0};
    std::optional<SmithPoint> hovered_;
    int hoveredTrace_{-1};
    int hitTrace_{-1};
    std::function<void(double)> activated_;
};

SmithChartView::SmithChartView(QWidget* parent)
    : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(3);
    auto* controls = new QHBoxLayout;
    controls->setContentsMargins(0, 0, 0, 0);
    controls->setSpacing(6);
    source_ = new QComboBox(this);
    source_->setObjectName(QStringLiteral("smithSource"));
    source_->setToolTip(tr("Which feedpoint to show"));
    swrCircle_ = new QComboBox(this);
    swrCircle_->setObjectName(QStringLiteral("smithSwrCircle"));
    swrCircle_->setToolTip(tr("A constant-SWR circle about the centre"));
    swrCircle_->addItem(tr("No SWR circle"), 0.0);
    for (const auto swr : {1.5, 2.0, 3.0})
        swrCircle_->addItem(tr("SWR %1 circle").arg(formatAxisTick(swr, 0.1)), swr);
    auto* loadMeasured = new QPushButton(tr("Measured…"), this);
    loadMeasured->setObjectName(QStringLiteral("smithLoadMeasured"));
    loadMeasured->setToolTip(tr("Show a measured .s1p file (S11) over the model"));
    removeMeasured_ = new QToolButton(this);
    removeMeasured_->setObjectName(QStringLiteral("smithRemoveMeasured"));
    removeMeasured_->setText(QStringLiteral("✕"));
    removeMeasured_->setAutoRaise(true);
    removeMeasured_->setVisible(false);
    auto* exportImage = new QPushButton(tr("Image…"), this);
    exportImage->setObjectName(QStringLiteral("smithExportImage"));
    exportImage->setToolTip(tr("Export the Smith chart as an image"));
    auto* exportData = new QPushButton(tr("CSV…"), this);
    exportData->setObjectName(QStringLiteral("smithExportData"));
    exportData->setToolTip(tr("Export the feedpoint impedance, Γ, SWR and return loss as CSV"));
    controls->addWidget(source_);
    controls->addWidget(swrCircle_);
    controls->addWidget(loadMeasured);
    controls->addWidget(removeMeasured_);
    controls->addStretch();
    controls->addWidget(exportImage);
    controls->addWidget(exportData);
    chart_ = new SmithChartWidget(this);
    chart_->setObjectName(QStringLiteral("smithChart"));
    chart_->setToolTip(tr("Click a point to select its frequency"));
    layout->addLayout(controls);
    layout->addWidget(chart_, 1);

    const auto saved = QSettings{}.value(SwrCircleKey, 2.0).toDouble();
    swrCircle_->setCurrentIndex(std::max(0, swrCircle_->findData(saved)));
    chart_->setSwrCircle(swrCircle_->currentData().toDouble());
    connect(swrCircle_, &QComboBox::currentIndexChanged, this, [this] {
        const auto swr = swrCircle_->currentData().toDouble();
        QSettings{}.setValue(SwrCircleKey, swr);
        chart_->setSwrCircle(swr);
    });
    connect(source_, &QComboBox::currentIndexChanged, this, [this] { refreshChart(); });
    connect(loadMeasured, &QPushButton::clicked, this, [this] { if (loadMeasured_) loadMeasured_(); });
    connect(removeMeasured_, &QToolButton::clicked, this,
        [this] { if (removeMeasuredRequested_) removeMeasuredRequested_(); });
    connect(exportImage, &QPushButton::clicked, this, &SmithChartView::exportImage);
    connect(exportData, &QPushButton::clicked, this, &SmithChartView::exportData);
    refreshSources();
}

void SmithChartView::setResults(ResultData::Pointer data, const QString& /*runDirectory*/)
{
    data_ = data ? std::move(data) : ResultData::empty();
    referenceImpedanceOhms_ = data_->result().referenceImpedanceOhms;
    refreshSources();
}

void SmithChartView::setReferenceResults(ResultData::Pointer data, QString label)
{
    referenceData_ = std::move(data);
    referenceLabel_ = std::move(label);
    refreshChart();
}

void SmithChartView::clearReferenceResults()
{
    referenceData_.reset();
    referenceLabel_.clear();
    refreshChart();
}

void SmithChartView::setReferenceVisible(bool visible)
{
    referenceVisible_ = visible;
    refreshChart();
}

void SmithChartView::setReferenceImpedance(double ohms)
{
    referenceImpedanceOhms_ = ohms;
    refreshChart();
}

void SmithChartView::setSelectedFrequency(double frequencyMHz)
{
    chart_->setSelectedFrequency(frequencyMHz);
}

void SmithChartView::setLivePoints(std::vector<analysis::FeedpointResult> points)
{
    livePoints_ = std::move(points);
    refreshSources();
}

void SmithChartView::setMeasured(MeasuredData::Pointer measured)
{
    measured_ = std::move(measured);
    removeMeasured_->setVisible(measured_ != nullptr);
    removeMeasured_->setToolTip(measured_ ? tr("Remove %1").arg(measured_->name) : QString{});
    refreshChart();
}

void SmithChartView::setFrequencyActivatedCallback(std::function<void(double)> callback)
{
    chart_->setFrequencyActivatedCallback(std::move(callback));
}

void SmithChartView::setMeasuredCallbacks(std::function<void()> load, std::function<void()> remove)
{
    loadMeasured_ = std::move(load);
    removeMeasuredRequested_ = std::move(remove);
}

auto SmithChartView::exportedImage() const -> QPixmap
{
    return chart_->exportImage();
}

void SmithChartView::refreshSources()
{
    // Every source in the run or its live points, by tag and segment.
    std::vector<std::pair<int, int>> sources;
    const auto add = [&sources](const auto& feedpoints) {
        for (const auto& point : feedpoints) {
            const std::pair source{point.wireTag, point.segment};
            if (std::ranges::find(sources, source) == sources.end()) sources.push_back(source);
        }
    };
    add(data_->result().feedpoints);
    add(livePoints_);
    std::ranges::sort(sources);
    const auto selected = source_->currentData();
    const QSignalBlocker blocker(source_);
    source_->clear();
    source_->addItem(tr("All sources"));
    for (const auto& [tag, segment] : sources)
        source_->addItem(sourceName(tag, segment), QPoint(tag, segment));
    source_->setCurrentIndex(std::max(0, source_->findData(selected)));
    source_->setVisible(sources.size() > 1);
    refreshChart();
}

void SmithChartView::refreshChart()
{
    const auto picked = source_->currentData();
    const auto shown = [&picked](const analysis::FeedpointResult& point) {
        return !picked.isValid() || picked.toPoint() == QPoint(point.wireTag, point.segment);
    };
    std::map<std::pair<int, int>, std::vector<analysis::FeedpointResult>> bySource;
    for (const auto& point : data_->result().feedpoints) {
        if (shown(point)) bySource[{point.wireTag, point.segment}].push_back(point);
    }
    for (const auto& point : livePoints_) {
        if (shown(point)) bySource.try_emplace({point.wireTag, point.segment});
    }
    std::vector<SmithTrace> traces;
    std::vector<SmithLivePoint> live;
    const auto several = bySource.size() > 1;
    auto colorIndex = 0;
    for (auto& [source, points] : bySource) {
        std::ranges::stable_sort(points, {}, &analysis::FeedpointResult::frequencyMHz);
        const auto color = traceColor(palette(), colorIndex++);
        SmithTrace trace{several ? sourceName(source.first, source.second) : tr("Model"), color, {}};
        for (const auto& point : points) trace.points.push_back({point.frequencyMHz, point.impedance});
        const auto index = static_cast<int>(traces.size());
        traces.push_back(std::move(trace));
        for (const auto& point : livePoints_) {
            if (point.wireTag == source.first && point.segment == source.second)
                live.push_back({index, {point.frequencyMHz, point.impedance}});
        }
        if (!referenceVisible_ || !referenceData_) continue;
        SmithTrace overlay{tr("Overlay %1%2").arg(referenceLabel_,
                               several ? QStringLiteral(" ") + sourceName(source.first, source.second)
                                       : QString{}),
            color, {}, true};
        auto matched = analysis::matchingReferenceFeedpoints(points,
            referenceData_->result().feedpoints);
        std::ranges::stable_sort(matched, {}, &analysis::FeedpointResult::frequencyMHz);
        for (const auto& point : matched)
            overlay.points.push_back({point.frequencyMHz, point.impedance});
        if (!overlay.points.empty()) traces.push_back(std::move(overlay));
    }
    // The whole file, whichever source is picked: it measured one port.
    if (measured_) {
        SmithTrace trace{measured_->name, measuredTraceColor(), {}, false, true};
        for (const auto& point : measured_->points)
            trace.points.push_back({point.frequencyMHz, point.impedance});
        traces.push_back(std::move(trace));
    }
    chart_->setTraces(std::move(traces), std::move(live), referenceImpedanceOhms_);
}

void SmithChartView::exportImage()
{
    const auto path = QFileDialog::getSaveFileName(this, tr("Export Smith Chart"),
        QStringLiteral("smith-chart.png"), tr("PNG image (*.png);;JPEG image (*.jpg *.jpeg)"));
    if (!path.isEmpty()) exportedImage().save(path);
}

void SmithChartView::exportData()
{
    const auto path = QFileDialog::getSaveFileName(this, tr("Export Smith Chart Data"),
        QStringLiteral("smith-chart.csv"), tr("CSV file (*.csv)"));
    if (path.isEmpty()) return;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return;
    QTextStream output(&file);
    output << "frequency_mhz,wire_tag,segment,r_ohms,x_ohms,z0_ohms,gamma_magnitude,"
              "gamma_angle_degrees,swr,return_loss_db\n";
    auto points = data_->result().feedpoints;
    std::ranges::stable_sort(points, {}, [](const auto& point) {
        return std::tuple{point.wireTag, point.segment, point.frequencyMHz};
    });
    const auto number = [](double value) { return QString::number(value, 'g', 10); };
    for (const auto& point : points) {
        const auto values = analysis::reflectionValues(point.impedance, referenceImpedanceOhms_);
        output << number(point.frequencyMHz) << ',' << point.wireTag << ',' << point.segment << ','
               << number(point.impedance.real()) << ',' << number(point.impedance.imag()) << ','
               << number(referenceImpedanceOhms_) << ','
               << (values ? number(values->magnitude) : QString{}) << ','
               << (values ? number(values->angleDegrees) : QString{}) << ','
               << (values && std::isfinite(values->swr) ? number(values->swr) : QStringLiteral("inf"))
               << ','
               << (values && std::isfinite(values->returnLossDb) ? number(values->returnLossDb)
                                                                  : QStringLiteral("inf"))
               << '\n';
    }
}

}
