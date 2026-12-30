#include "ui/analysis/SweepPlotsView.h"

#include "analysis/FrequencyComparison.h"
#include "analysis/HistoricalOverlayCompatibility.h"
#include "ui/DisplayFormat.h"
#include "ui/ElidedLabel.h"
#include "ui/analysis/FeedPartStyle.h"

#include <QComboBox>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QSettings>
#include <QSplitter>
#include <QToolTip>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

namespace necwb::ui {
namespace {

enum class AxisSide {
    Left,
    Right,
};

enum class AxisScale {
    Linear,
    Log10,
};

enum class TickStyle {
    Linear,
    Swr,
    Resistance,
};

enum class SwrScaleMode {
    Logarithmic,
    Linear,
    LimitThree,
    LimitFive,
};

enum class PlotKind {
    Impedance,
    Swr,
    Linear,
};

// Space around the plot area for title, legend, tick labels and axis titles.
constexpr auto plotTopMargin = 68;
constexpr auto plotBottomMargin = 48;
constexpr auto plotLeftMargin = 96;
constexpr auto plotRightMarginSingleAxis = 22;
constexpr auto plotRightMarginDualAxes = 98;
// Stacked sweep plots never shrink below this, so the plot area keeps room for ticks.
constexpr auto minimumPlotAreaHeight = 90;
constexpr auto minimumSweepPlotHeight = plotTopMargin + plotBottomMargin + minimumPlotAreaHeight;
// A compact plot keeps only its tick labels around the plot area.
constexpr auto compactTopMargin = 6;
constexpr auto compactBottomMargin = 18;
constexpr auto compactLeftMargin = 34;
constexpr auto compactRightMargin = 18;
constexpr auto compactPlotHeight = 80;

auto sameFrequency(double first, double second) -> bool
{
    return first == second || (std::isnan(first) && std::isnan(second));
}

struct PlotSeries {
    QString name;
    QString unit;
    QColor color;
    AxisSide axis{AxisSide::Left};
    std::vector<QPointF> points;
    Qt::PenStyle lineStyle{Qt::SolidLine};
    bool showMarkers{true};
    bool reference{};
    // A measured file's: its frequencies are not the model's, so a double-click never picks one.
    // Its legend entries are the plot's measured entries (MeasuredLegend), not the series' own.
    bool measured{};
    // The indices of points the line does not reach from the point before: a measured file's
    // dropped samples, which the trace never joins across.
    std::vector<std::size_t> breaksBefore{};

    [[nodiscard]] auto breakBefore(std::size_t index) const -> bool
    {
        return std::ranges::binary_search(breaksBefore, index);
    }
};

// A legend entry for the measured file (one per measured trace: SWR, or R and X): shown or
// hidden, a click on any of them toggles it.
struct MeasuredLegend {
    QString text{};
    QColor color{};
    bool shown{true};
    QString toolTip{};
    Qt::PenStyle style{Qt::DashDotLine};
};

struct AxisTick {
    double value{};
    double position{};
};

struct PlotAxis {
    QString label;
    QColor color;
    AxisScale scale{AxisScale::Linear};
    TickStyle tickStyle{TickStyle::Linear};
    double minimum{};
    double maximum{1.0};
    std::vector<AxisTick> ticks;
    bool valid{};
};

auto transformed(double value, AxisScale scale) -> double
{
    if (scale == AxisScale::Linear) return value;
    return value > 0.0 ? std::log10(value) : std::numeric_limits<double>::quiet_NaN();
}

auto axisPosition(double value, const PlotAxis& axis) -> double
{
    const auto mapped = transformed(value, axis.scale);
    const auto minimum = transformed(axis.minimum, axis.scale);
    const auto maximum = transformed(axis.maximum, axis.scale);
    if (!std::isfinite(mapped) || !std::isfinite(minimum) || maximum <= minimum)
        return std::numeric_limits<double>::quiet_NaN();
    return (mapped - minimum) / (maximum - minimum);
}

auto niceLinearStep(double range) -> double
{
    const auto rawStep = std::max(1.0, range / 6.0);
    const auto magnitude = std::pow(10.0, std::floor(std::log10(rawStep)));
    const auto normalized = rawStep / magnitude;
    const auto multiplier = normalized <= 1.0 ? 1.0
        : normalized <= 2.0 ? 2.0 : normalized <= 5.0 ? 5.0 : 10.0;
    return multiplier * magnitude;
}

auto makeLinearAxis(QString label, QColor color, const std::vector<double>& values,
    bool includeZero, std::optional<std::pair<double, double>> fixedRange = {}) -> PlotAxis
{
    PlotAxis axis;
    axis.label = std::move(label);
    axis.color = std::move(color);
    axis.scale = AxisScale::Linear;
    axis.tickStyle = TickStyle::Linear;
    if (fixedRange) {
        axis.minimum = fixedRange->first;
        axis.maximum = fixedRange->second;
    } else {
        auto minimum = std::numeric_limits<double>::infinity();
        auto maximum = -std::numeric_limits<double>::infinity();
        for (const auto value : values) {
            if (!std::isfinite(value)) continue;
            minimum = std::min(minimum, value);
            maximum = std::max(maximum, value);
        }
        if (!std::isfinite(minimum)) return axis;
        const auto dataMinimum = minimum;
        const auto dataMaximum = maximum;
        if (includeZero) {
            minimum = std::min(0.0, minimum);
            maximum = std::max(0.0, maximum);
        }
        if (minimum == maximum) {
            const auto padding = std::max(1.0, std::abs(minimum) * 0.1);
            minimum -= padding;
            maximum += padding;
        } else {
            const auto padding = (maximum - minimum) * 0.06;
            minimum -= padding;
            maximum += padding;
        }
        const auto step = niceLinearStep(maximum - minimum);
        axis.minimum = std::floor(minimum / step) * step;
        axis.maximum = std::ceil(maximum / step) * step;
        if (includeZero && dataMinimum >= 0.0) axis.minimum = 0.0;
        if (includeZero && dataMaximum <= 0.0) axis.maximum = 0.0;
    }
    if (axis.maximum <= axis.minimum) return axis;
    const auto step = niceLinearStep(axis.maximum - axis.minimum);
    for (auto value = axis.minimum; value <= axis.maximum + step * 0.25; value += step)
        axis.ticks.push_back({value, (value - axis.minimum) / (axis.maximum - axis.minimum)});
    axis.valid = true;
    return axis;
}

auto engineeringCeiling(double value, std::span<const double> multipliers) -> double
{
    if (!std::isfinite(value) || value <= 0.0) return 1.0;
    const auto decade = std::pow(10.0, std::floor(std::log10(value)));
    for (const auto multiplier : multipliers)
        if (multiplier * decade >= value) return multiplier * decade;
    return 10.0 * decade;
}

auto makeLogAxis(QString label, QColor color, const std::vector<double>& values,
    TickStyle tickStyle, std::optional<double> fixedMinimum = {}) -> PlotAxis
{
    PlotAxis axis;
    axis.label = std::move(label);
    axis.color = std::move(color);
    axis.scale = AxisScale::Log10;
    axis.tickStyle = tickStyle;
    auto minimum = std::numeric_limits<double>::infinity();
    auto maximum = -std::numeric_limits<double>::infinity();
    for (const auto value : values) {
        if (!std::isfinite(value) || value <= 0.0) continue;
        minimum = std::min(minimum, value);
        maximum = std::max(maximum, value);
    }
    if (!std::isfinite(minimum)) return axis;

    if (fixedMinimum) {
        axis.minimum = *fixedMinimum;
        constexpr std::array swrMultipliers{1.0, 1.2, 1.5, 2.0, 3.0, 5.0, 10.0};
        axis.maximum = engineeringCeiling(std::max(maximum, axis.minimum * 1.01), swrMultipliers);
    } else {
        axis.minimum = std::pow(10.0, std::floor(std::log10(minimum)));
        constexpr std::array resistanceMultipliers{1.0, 2.0, 4.0, 10.0};
        axis.maximum = engineeringCeiling(maximum, resistanceMultipliers);
    }
    if (axis.maximum <= axis.minimum) axis.maximum = axis.minimum * 10.0;

    const auto addTicks = [&axis](std::span<const double> multipliers) {
        const auto firstDecade = static_cast<int>(std::floor(std::log10(axis.minimum))) - 1;
        const auto lastDecade = static_cast<int>(std::ceil(std::log10(axis.maximum))) + 1;
        for (auto exponent = firstDecade; exponent <= lastDecade; ++exponent) {
            const auto decade = std::pow(10.0, exponent);
            for (const auto multiplier : multipliers) {
                const auto value = multiplier * decade;
                if (value < axis.minimum * (1.0 - 1.0e-9)
                    || value > axis.maximum * (1.0 + 1.0e-9)) continue;
                axis.ticks.push_back({value, axisPosition(value, axis)});
            }
        }
    };
    if (tickStyle == TickStyle::Swr) {
        constexpr std::array multipliers{1.0, 1.2, 1.5, 2.0, 3.0, 5.0};
        addTicks(multipliers);
    } else {
        constexpr std::array multipliers{1.0, 2.0, 4.0};
        addTicks(multipliers);
    }
    axis.valid = !axis.ticks.empty();
    return axis;
}

auto collectValues(const std::vector<PlotSeries>& series, AxisSide side) -> std::vector<double>
{
    std::vector<double> values;
    for (const auto& item : series) {
        if (item.axis != side) continue;
        for (const auto& point : item.points) values.push_back(point.y());
    }
    return values;
}

}

class SweepPlotWidget final : public QWidget {
public:
    explicit SweepPlotWidget(QWidget* parent = nullptr)
        : QWidget(parent)
    {
        setMinimumHeight(240);
        setMouseTracking(true);
    }

    void setImpedancePlot(std::vector<PlotSeries> series, bool atRadio = false)
    {
        title_ = atRadio ? tr("Resistance and Reactance at the Radio")
                         : tr("Feedpoint Resistance and Reactance");
        setProperty("title", title_);
        xAxisLabel_ = tr("Frequency (MHz)");
        series_ = std::move(series);
        plotKind_ = PlotKind::Impedance;
        rebuildAxes();
        setSeriesProperties();
        clearHover();
        update();
    }

    void setSwrPlot(QString label, std::vector<PlotSeries> series,
        const QString& referenceImpedance = {})
    {
        title_ = referenceImpedance.isEmpty() ? tr("Standing-Wave Ratio")
            : tr("Standing-Wave Ratio · Z0 %1").arg(referenceImpedance);
        setProperty("title", title_);
        xAxisLabel_ = tr("Frequency (MHz)");
        leftAxisLabel_ = std::move(label);
        series_ = std::move(series);
        plotKind_ = PlotKind::Swr;
        rebuildAxes();
        setSeriesProperties();
        clearHover();
        update();
    }

    void setSelectedFrequency(double frequencyMHz)
    {
        selectedFrequencyMHz_ = frequencyMHz;
        selectedCaption_ = tr("Selected %1 MHz").arg(formatDecimal(frequencyMHz));
        setProperty("selectedFrequencyMHz", frequencyMHz);
        update();
    }

    void setEmptyMessage(QString message)
    {
        emptyMessage_ = std::move(message);
        update();
    }

    void setLinearPlot(QString title, QString xAxisLabel, QString yAxisLabel,
        std::vector<PlotSeries> series, std::optional<double> selectedX = {})
    {
        title_ = std::move(title);
        xAxisLabel_ = std::move(xAxisLabel);
        leftAxisLabel_ = std::move(yAxisLabel);
        series_ = std::move(series);
        plotKind_ = PlotKind::Linear;
        selectedFrequencyMHz_ = selectedX.value_or(
            std::numeric_limits<double>::quiet_NaN());
        selectedCaption_ = selectedX
            ? tr("Best: %1").arg(formatDecimal(*selectedX)) : QString{};
        rebuildAxes();
        clearHover();
        setProperty("pointCount", series_.empty()
            ? 0 : static_cast<int>(series_.front().points.size()));
        setSeriesProperties();
        QStringList seriesStyles;
        for (const auto& item : series_)
            seriesStyles.append(QString::number(static_cast<int>(item.lineStyle)));
        setProperty("seriesStyles", seriesStyles);
        setProperty("xAxisLabel", xAxisLabel_);
        setProperty("xValuesAscending", series_.empty()
            || std::ranges::is_sorted(series_.front().points, {}, &QPointF::x));
        setProperty("bestX", selectedFrequencyMHz_);
        update();
    }

    void setXActivatedCallback(std::function<void(double)> callback)
    {
        xActivatedCallback_ = std::move(callback);
    }

    // Keeps the right-axis gutter even without a right axis, so stacked plots line up in x.
    void setReserveRightAxis(bool reserve)
    {
        reserveRightAxis_ = reserve;
        update();
    }

    void setHoverCallback(std::function<void(double)> callback)
    {
        hoverCallback_ = std::move(callback);
    }

    // The measured file's legend entries, or none; a click on any of them calls the callback.
    void setMeasuredLegend(std::vector<MeasuredLegend> legend)
    {
        measuredLegend_ = std::move(legend);
        update();
    }

    void setMeasuredLegendClickedCallback(std::function<void()> callback)
    {
        measuredLegendClicked_ = std::move(callback);
    }

    // Clicks the measured legend entry, as a user would: for the tests.
    void clickMeasuredLegend()
    {
        if (!measuredLegend_.empty() && measuredLegendClicked_) measuredLegendClicked_();
    }

    // Compact draws only the plot area and its tick labels, for a thumbnail.
    void setCompact(bool compact)
    {
        compact_ = compact;
        setMinimumHeight(compact ? compactPlotHeight : 240);
        QFont font;
        if (compact) font.setPointSizeF(font.pointSizeF() * 0.85);
        setFont(font);
        update();
    }

    void setHoverFrequency(double frequencyMHz)
    {
        if (sameFrequency(hoverFrequencyMHz_, frequencyMHz)) return;
        hoverFrequencyMHz_ = frequencyMHz;
        update();
    }

    void setSwrScaleMode(SwrScaleMode mode)
    {
        swrScaleMode_ = mode;
        setProperty("scaleMode", static_cast<int>(mode));
        rebuildAxes();
        clearHover();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), palette().brush(QPalette::Base));
        painter.setPen(palette().color(QPalette::Text));
        if (!compact_) {
            auto titleFont = painter.font();
            titleFont.setBold(true);
            painter.setFont(titleFont);
            painter.drawText(QRectF(14, 8, width() - 28, 24), Qt::AlignCenter, title_);
            titleFont.setBold(false);
            painter.setFont(titleFont);
        }

        const auto rightMargin = compact_ ? compactRightMargin
            : plotKind_ == PlotKind::Impedance || reserveRightAxis_
            ? plotRightMarginDualAxes : plotRightMarginSingleAxis;
        const auto leftMargin = compact_ ? compactLeftMargin : plotLeftMargin;
        const auto topMargin = compact_ ? compactTopMargin : plotTopMargin;
        const auto bottomMargin = compact_ ? compactBottomMargin : plotBottomMargin;
        plotRect_ = QRectF(leftMargin, topMargin, std::max(1, width() - leftMargin - rightMargin),
            std::max(1, height() - topMargin - bottomMargin));
        setPlotProperties();
        if (!boundsValid_) {
            painter.setPen(palette().color(QPalette::Mid));
            painter.drawText(plotRect_, Qt::AlignCenter, emptyMessage_);
            return;
        }

        if (!compact_) drawLegend(painter);
        drawAxes(painter);
        drawSeries(painter);
        drawSelectedFrequency(painter);
        drawLonePoints(painter);
        drawHoverFrequency(painter);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        auto nearestDistance = 12.0;
        auto nearestSeries = -1;
        auto nearestPoint = -1;
        if (boundsValid_) {
            for (auto seriesIndex = 0; seriesIndex < static_cast<int>(series_.size()); ++seriesIndex) {
                const auto& axis = series_[seriesIndex].axis == AxisSide::Left ? leftAxis_ : rightAxis_;
                for (auto pointIndex = 0;
                     pointIndex < static_cast<int>(series_[seriesIndex].points.size()); ++pointIndex) {
                    const auto screenPoint = mapPoint(series_[seriesIndex].points[pointIndex], axis);
                    if (!std::isfinite(screenPoint.x()) || !std::isfinite(screenPoint.y())) continue;
                    const auto distance = std::hypot(screenPoint.x() - event->position().x(),
                        screenPoint.y() - event->position().y());
                    if (distance < nearestDistance) {
                        nearestDistance = distance;
                        nearestSeries = seriesIndex;
                        nearestPoint = pointIndex;
                    }
                }
            }
        }
        if (nearestSeries != hoveredSeries_ || nearestPoint != hoveredPoint_) {
            hoveredSeries_ = nearestSeries;
            hoveredPoint_ = nearestPoint;
            update();
        }
        const auto overLegend = measuredLegendAt(event->position());
        setCursor(overLegend >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        if (hoveredSeries_ < 0) {
            publishHoverFrequency(std::numeric_limits<double>::quiet_NaN());
            if (overLegend >= 0) {
                const auto& entry = measuredLegend_[static_cast<std::size_t>(overLegend)];
                QToolTip::showText(event->globalPosition().toPoint(),
                    (entry.toolTip.isEmpty() ? QString{} : entry.toolTip + QLatin1Char('\n'))
                        + (entry.shown ? tr("Click to hide the measured file")
                                       : tr("Click to show the measured file")),
                    this);
            } else {
                QToolTip::hideText();
            }
            return;
        }
        const auto frequency = series_[hoveredSeries_].points[hoveredPoint_].x();
        publishHoverFrequency(frequency);
        QStringList rows{tr("%1: %2").arg(xAxisLabel_, formatDecimal(frequency))};
        for (const auto& series : series_) {
            const auto found = std::ranges::find_if(series.points, [frequency](const auto& point) {
                return std::abs(point.x() - frequency) < 1.0e-9;
            });
            if (found != series.points.end() && std::isfinite(found->y()))
                rows.push_back(tr("%1: %2 %3")
                    .arg(series.name, formatDecimal(found->y()), series.unit));
        }
        QToolTip::showText(event->globalPosition().toPoint(), rows.join(QLatin1Char('\n')), this);
    }

    // The measured legend entry under a point, or -1.
    [[nodiscard]] auto measuredLegendAt(QPointF position) const -> int
    {
        if (measuredLegend_.empty()) return -1;
        for (auto index = std::size_t{}; index < measuredLegendRects_.size(); ++index) {
            if (measuredLegendRects_[index].contains(position)) return static_cast<int>(index);
        }
        return -1;
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && measuredLegendAt(event->position()) >= 0
            && measuredLegendClicked_) {
            measuredLegendClicked_();
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent* event) override
    {
        auto nearestDistance = 12.0;
        std::optional<double> nearestX;
        for (const auto& series : series_) {
            if (series.measured) continue;
            const auto& axis = series.axis == AxisSide::Left ? leftAxis_ : rightAxis_;
            for (const auto& point : series.points) {
                const auto screenPoint = mapPoint(point, axis);
                if (!std::isfinite(screenPoint.x()) || !std::isfinite(screenPoint.y())) continue;
                const auto distance = std::hypot(screenPoint.x() - event->position().x(),
                    screenPoint.y() - event->position().y());
                if (distance < nearestDistance) {
                    nearestDistance = distance;
                    nearestX = point.x();
                }
            }
        }
        if (nearestX && xActivatedCallback_) xActivatedCallback_(*nearestX);
    }

    void leaveEvent(QEvent*) override
    {
        clearHover();
        publishHoverFrequency(std::numeric_limits<double>::quiet_NaN());
        QToolTip::hideText();
        update();
    }

private:
    void publishHoverFrequency(double frequencyMHz)
    {
        if (sameFrequency(hoverFrequencyMHz_, frequencyMHz)) return;
        setHoverFrequency(frequencyMHz);
        if (hoverCallback_) hoverCallback_(frequencyMHz);
    }

    void setSeriesProperties()
    {
        setProperty("seriesCount", static_cast<int>(series_.size()));
        setProperty("referenceSeriesCount", static_cast<int>(std::ranges::count_if(
            series_, [](const auto& series) { return series.reference; })));
        const auto measured = std::ranges::find_if(series_, &PlotSeries::measured);
        setProperty("measuredPointCount", measured == series_.end()
            ? 0 : static_cast<int>(measured->points.size()));
        setProperty("measuredBreakCount", measured == series_.end()
            ? 0 : static_cast<int>(measured->breaksBefore.size()));
        setProperty("measuredSeriesCount", static_cast<int>(
            std::ranges::count_if(series_, &PlotSeries::measured)));
        setProperty("referenceSeriesAreGhosted", std::ranges::all_of(series_, [](const auto& series) {
            return !series.reference
                || (series.lineStyle == Qt::DashLine && !series.showMarkers
                    && series.color.alpha() < 255);
        }));
    }

    void rebuildAxes()
    {
        const auto text = palette().color(QPalette::Text);
        const auto resistanceColor = palette().color(QPalette::Highlight);
        const auto reactanceColor = palette().color(QPalette::Link);
        if (plotKind_ == PlotKind::Impedance) {
            leftAxis_ = makeLogAxis(tr("R [Ω]"), resistanceColor,
                collectValues(series_, AxisSide::Left), TickStyle::Resistance);
            rightAxis_ = makeLinearAxis(tr("X [Ω]"), reactanceColor,
                collectValues(series_, AxisSide::Right), true);
        } else if (plotKind_ == PlotKind::Linear) {
            leftAxis_ = makeLinearAxis(leftAxisLabel_, text,
                collectValues(series_, AxisSide::Left), true);
            rightAxis_ = {};
        } else if (swrScaleMode_ == SwrScaleMode::Logarithmic) {
            leftAxis_ = makeLogAxis(leftAxisLabel_, text,
                collectValues(series_, AxisSide::Left), TickStyle::Swr, 1.0);
            rightAxis_ = {};
        } else if (swrScaleMode_ == SwrScaleMode::LimitThree
            || swrScaleMode_ == SwrScaleMode::LimitFive) {
            const auto maximum = swrScaleMode_ == SwrScaleMode::LimitThree ? 3.0 : 5.0;
            leftAxis_ = makeLinearAxis(leftAxisLabel_, text,
                collectValues(series_, AxisSide::Left), false, {{1.0, maximum}});
            rightAxis_ = {};
        } else {
            leftAxis_ = makeLinearAxis(leftAxisLabel_, text,
                collectValues(series_, AxisSide::Left), false);
            leftAxis_.minimum = std::max(1.0, leftAxis_.minimum);
            rightAxis_ = {};
        }
        calculateXBounds();
        boundsValid_ = leftAxis_.valid
            && (plotKind_ != PlotKind::Impedance || rightAxis_.valid)
            && std::isfinite(xMinimum_) && xMaximum_ > xMinimum_;
    }

    void calculateXBounds()
    {
        xMinimum_ = std::numeric_limits<double>::infinity();
        xMaximum_ = -std::numeric_limits<double>::infinity();
        for (const auto& series : series_) {
            for (const auto& point : series.points) {
                if (!std::isfinite(point.x())) continue;
                xMinimum_ = std::min(xMinimum_, point.x());
                xMaximum_ = std::max(xMaximum_, point.x());
            }
        }
        if (xMinimum_ == xMaximum_) {
            const auto padding = std::max(0.1, std::abs(xMinimum_) * 0.01);
            xMinimum_ -= padding;
            xMaximum_ += padding;
        }
    }

    void drawLegend(QPainter& painter)
    {
        measuredLegendRects_.clear();
        // The measured file's entries come from measuredLegend_, shown or hidden; its series
        // (R and X, or SWR) have none of their own.
        struct Entry {
            QString text;
            QColor color;
            Qt::PenStyle style;
            bool measured{};
            bool hidden{};
        };
        std::vector<Entry> entries;
        for (const auto& series : series_) {
            if (!series.measured)
                entries.push_back({series.name, series.color, series.lineStyle, false, false});
        }
        QStringList measuredTexts;
        QVariantList measuredStyles;
        for (const auto& legend : measuredLegend_) {
            auto color = legend.color;
            if (!legend.shown) color.setAlpha(90);
            entries.push_back({legend.shown ? legend.text : tr("%1 (hidden)").arg(legend.text),
                color, legend.style, true, !legend.shown});
            measuredTexts.push_back(entries.back().text);
            measuredStyles.push_back(static_cast<int>(legend.style));
        }
        setProperty("measuredLegendText", measuredTexts.value(0));
        setProperty("measuredLegendTexts", measuredTexts);
        setProperty("measuredLegendStyles", measuredStyles);
        setProperty("measuredLegendRect", QRectF{});
        setProperty("measuredLegendRects", QVariantList{});
        if (entries.empty()) {
            setProperty("legendFits", true);
            setProperty("legendLabels", QStringList{});
            return;
        }
        const auto legendY = 48.0;
        const auto entryWidth = plotRect_.width() / static_cast<double>(entries.size());
        QStringList visibleLabels;
        for (auto index = std::size_t{}; index < entries.size(); ++index) {
            const auto& entry = entries[index];
            const auto legendX = plotRect_.left() + entryWidth * static_cast<double>(index);
            painter.setPen(QPen(entry.color, 2, entry.style));
            painter.drawLine(QPointF(legendX, legendY), QPointF(legendX + 18, legendY));
            auto textColor = palette().color(QPalette::Text);
            if (entry.hidden) textColor = palette().color(QPalette::PlaceholderText);
            painter.setPen(textColor);
            const auto labelWidth = std::max(1, static_cast<int>(entryWidth) - 27);
            const auto label = painter.fontMetrics().elidedText(
                entry.text, Qt::ElideRight, labelWidth);
            painter.drawText(QRectF(legendX + 23, legendY - 9,
                std::max(1.0, entryWidth - 27.0), 18),
                Qt::AlignLeft | Qt::AlignVCenter, label);
            visibleLabels.push_back(label);
            if (entry.measured) {
                measuredLegendRects_.emplace_back(legendX - 2, legendY - 10,
                    std::min(entryWidth, 27.0 + painter.fontMetrics().horizontalAdvance(label)), 20);
            }
        }
        QVariantList rects;
        for (const auto& rect : measuredLegendRects_) rects.push_back(rect);
        setProperty("measuredLegendRect",
            measuredLegendRects_.empty() ? QRectF{} : measuredLegendRects_.front());
        setProperty("measuredLegendRects", rects);
        setProperty("legendFits", true);
        setProperty("legendLabels", visibleLabels);
        setProperty("legendRect", QRectF(plotRect_.left(), legendY - 10, plotRect_.width(), 20));
    }

    void drawAxes(QPainter& painter)
    {
        const auto gridColor = palette().color(QPalette::Mid);
        constexpr auto xTickCount = 5;
        painter.setPen(QPen(gridColor, 1, Qt::DotLine));
        for (auto tick = 0; tick <= xTickCount; ++tick) {
            const auto fraction = static_cast<double>(tick) / xTickCount;
            const auto x = plotRect_.left() + fraction * plotRect_.width();
            painter.drawLine(QPointF(x, plotRect_.top()), QPointF(x, plotRect_.bottom()));
        }
        for (const auto& tick : leftAxis_.ticks) {
            const auto y = plotRect_.bottom() - tick.position * plotRect_.height();
            painter.drawLine(QPointF(plotRect_.left(), y), QPointF(plotRect_.right(), y));
        }

        painter.setPen(palette().color(QPalette::Text));
        painter.drawRect(plotRect_);
        const auto xTickStep = (xMaximum_ - xMinimum_) / xTickCount;
        QStringList xTickLabels;
        for (auto tick = 0; tick <= xTickCount; ++tick) {
            const auto fraction = static_cast<double>(tick) / xTickCount;
            const auto xValue = xMinimum_ + fraction * (xMaximum_ - xMinimum_);
            const auto x = plotRect_.left() + fraction * plotRect_.width();
            const auto label = formatAxisTick(xValue, xTickStep);
            xTickLabels.push_back(label);
            painter.drawText(QRectF(x - 42, plotRect_.bottom() + (compact_ ? 1 : 5), 84, 20),
                Qt::AlignHCenter | Qt::AlignTop, label);
        }
        setProperty("xAxisTickLabels", xTickLabels);
        drawYAxis(painter, leftAxis_, AxisSide::Left);
        if (plotKind_ == PlotKind::Impedance)
            drawYAxis(painter, rightAxis_, AxisSide::Right);
        if (compact_) return;
        painter.setPen(palette().color(QPalette::Text));
        painter.drawText(QRectF(plotRect_.left(), height() - 25, plotRect_.width(), 20),
            Qt::AlignCenter, xAxisLabel_);
    }

    void drawYAxis(QPainter& painter, const PlotAxis& axis, AxisSide side)
    {
        painter.setPen(axis.color);
        // Ticks run bottom to top; skip a label that would overlap the one below it.
        const auto minimumLabelSpacing = painter.fontMetrics().height();
        auto lastLabelY = std::numeric_limits<double>::infinity();
        auto visibleLabels = 0;
        for (const auto& tick : axis.ticks) {
            const auto y = plotRect_.bottom() - tick.position * plotRect_.height();
            if (lastLabelY - y < minimumLabelSpacing) continue;
            lastLabelY = y;
            ++visibleLabels;
            const auto labelRect = side == AxisSide::Left
                ? compact_ ? QRectF(0, y - 10, plotRect_.left() - 4, 20)
                           : QRectF(24, y - 10, plotRect_.left() - 34, 20)
                : QRectF(plotRect_.right() + 9, y - 10, width() - plotRect_.right() - 30, 20);
            painter.drawText(labelRect,
                (side == AxisSide::Left ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter,
                formatAxisTick(tick.value, 0.0));
        }
        setProperty(side == AxisSide::Left ? "leftAxisVisibleTickLabels"
            : "rightAxisVisibleTickLabels", visibleLabels);
        if (compact_) return;
        painter.save();
        if (side == AxisSide::Left) {
            painter.translate(15, plotRect_.center().y());
            painter.rotate(-90);
        } else {
            painter.translate(width() - 15, plotRect_.center().y());
            painter.rotate(90);
        }
        painter.drawText(QRectF(-plotRect_.height() / 2, -11, plotRect_.height(), 22),
            Qt::AlignCenter, axis.label);
        painter.restore();
    }

    void drawSeries(QPainter& painter)
    {
        for (auto seriesIndex = 0; seriesIndex < static_cast<int>(series_.size()); ++seriesIndex) {
            const auto& series = series_[seriesIndex];
            const auto& axis = series.axis == AxisSide::Left ? leftAxis_ : rightAxis_;
            QPainterPath path;
            bool started{};
            painter.setPen(QPen(series.color, 2, series.lineStyle));
            painter.setBrush(series.color);
            for (auto pointIndex = 0; pointIndex < static_cast<int>(series.points.size()); ++pointIndex) {
                const auto screenPoint = mapPoint(series.points[pointIndex], axis);
                if (!std::isfinite(screenPoint.x()) || !std::isfinite(screenPoint.y())) {
                    started = false;
                    continue;
                }
                if (series.breakBefore(static_cast<std::size_t>(pointIndex))) started = false;
                if (!started) {
                    path.moveTo(screenPoint);
                    started = true;
                } else {
                    path.lineTo(screenPoint);
                }
                if (series.showMarkers && !compact_) {
                    const auto radius = seriesIndex == hoveredSeries_ && pointIndex == hoveredPoint_
                        ? 5.0 : 3.0;
                    painter.drawEllipse(screenPoint, radius, radius);
                }
            }
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(path);
        }
    }

    // A point with no drawable neighbour has no line, and the frequency cursor through it
    // would hide its marker: each gets a ring over the cursor, compact plots included.
    void drawLonePoints(QPainter& painter)
    {
        auto count = 0;
        painter.save();
        for (const auto& series : series_) {
            const auto& axis = series.axis == AxisSide::Left ? leftAxis_ : rightAxis_;
            std::vector<QPointF> mapped;
            mapped.reserve(series.points.size());
            for (const auto& point : series.points) mapped.push_back(mapPoint(point, axis));
            const auto drawable = [&mapped](std::size_t index) {
                return index < mapped.size() && std::isfinite(mapped[index].x())
                    && std::isfinite(mapped[index].y());
            };
            // Joined to a neighbour: both drawable and no break between them.
            const auto joinedBefore = [&](std::size_t index) {
                return index > 0 && drawable(index) && drawable(index - 1)
                    && !series.breakBefore(index);
            };
            for (std::size_t index = 0; index < mapped.size(); ++index) {
                if (!drawable(index) || joinedBefore(index) || joinedBefore(index + 1))
                    continue;
                painter.setPen(QPen(palette().color(QPalette::Base), 1.5));
                painter.setBrush(series.color);
                painter.drawEllipse(mapped[index], 4.5, 4.5);
                ++count;
            }
        }
        painter.restore();
        setProperty("loneMarkerCount", count);
    }

    void drawSelectedFrequency(QPainter& painter)
    {
        if (!std::isfinite(selectedFrequencyMHz_)
            || selectedFrequencyMHz_ < xMinimum_ || selectedFrequencyMHz_ > xMaximum_) return;
        const auto x = plotRect_.left()
            + (selectedFrequencyMHz_ - xMinimum_) / (xMaximum_ - xMinimum_) * plotRect_.width();
        painter.setPen(QPen(palette().color(QPalette::Highlight), 2, Qt::DashLine));
        painter.drawLine(QPointF(x, plotRect_.top()), QPointF(x, plotRect_.bottom()));
        if (compact_ || selectedCaption_.isEmpty()) return;
        const auto box = selectedCaptionRect(painter.fontMetrics(), x);
        setProperty("selectedCaptionRect", box);
        if (box.isEmpty()) return;
        // On the plot's background, so a trace under it never hides the words.
        auto background = palette().color(QPalette::Base);
        background.setAlpha(220);
        painter.fillRect(box, background);
        painter.drawText(box, Qt::AlignCenter, selectedCaption_);
    }

    // Where the selected frequency's caption goes: inside the plot area, just under its top
    // edge, beside the cursor line (right of it, or left where the right has no room), and
    // pushed in from the plot's sides. So it never covers a tick label, an axis title or the
    // legend, all of which lie outside the plot area. Empty when the plot is too narrow for it.
    [[nodiscard]] auto selectedCaptionRect(const QFontMetrics& metrics, double x) const -> QRectF
    {
        constexpr auto inset = 3.0;
        constexpr auto gap = 5.0;
        const auto width = metrics.horizontalAdvance(selectedCaption_) + 8.0;
        const auto height = metrics.height() + 2.0;
        if (width > plotRect_.width() - 2 * inset || height > plotRect_.height() - 2 * inset)
            return {};
        auto left = x + gap;
        if (left + width > plotRect_.right() - inset) left = x - gap - width;
        left = std::clamp(left, plotRect_.left() + inset, plotRect_.right() - inset - width);
        return {left, plotRect_.top() + inset, width, height};
    }

    void drawHoverFrequency(QPainter& painter)
    {
        if (!std::isfinite(hoverFrequencyMHz_)
            || hoverFrequencyMHz_ < xMinimum_ || hoverFrequencyMHz_ > xMaximum_) return;
        const auto x = plotRect_.left()
            + (hoverFrequencyMHz_ - xMinimum_) / (xMaximum_ - xMinimum_) * plotRect_.width();
        auto color = palette().color(QPalette::Text);
        color.setAlpha(140);
        painter.setPen(QPen(color, 1, Qt::DotLine));
        painter.drawLine(QPointF(x, plotRect_.top()), QPointF(x, plotRect_.bottom()));
    }

    [[nodiscard]] auto mapPoint(const QPointF& point, const PlotAxis& axis) const -> QPointF
    {
        const auto yPosition = axisPosition(point.y(), axis);
        if (!std::isfinite(point.x()) || !std::isfinite(yPosition))
            return {std::numeric_limits<double>::quiet_NaN(),
                std::numeric_limits<double>::quiet_NaN()};
        return {
            plotRect_.left() + (point.x() - xMinimum_) / (xMaximum_ - xMinimum_) * plotRect_.width(),
            plotRect_.bottom() - std::clamp(yPosition, 0.0, 1.0) * plotRect_.height(),
        };
    }

    void setPlotProperties()
    {
        setProperty("plotLeftMargin", plotRect_.left());
        setProperty("plotRightMargin", width() - plotRect_.right());
        setProperty("leftAxisScale", static_cast<int>(leftAxis_.scale));
        setProperty("leftAxisMinimum", leftAxis_.minimum);
        setProperty("leftAxisMaximum", leftAxis_.maximum);
        setProperty("leftAxisTickCount", static_cast<int>(leftAxis_.ticks.size()));
        setProperty("rightAxisScale", static_cast<int>(rightAxis_.scale));
        setProperty("rightAxisMinimum", rightAxis_.minimum);
        setProperty("rightAxisMaximum", rightAxis_.maximum);
        setProperty("rightAxisTickCount", static_cast<int>(rightAxis_.ticks.size()));
        setProperty("dualAxes", plotKind_ == PlotKind::Impedance);
    }

    void clearHover()
    {
        hoveredSeries_ = -1;
        hoveredPoint_ = -1;
    }

    QString title_;
    QString xAxisLabel_{tr("Frequency (MHz)")};
    QString leftAxisLabel_;
    QString selectedCaption_;
    QString emptyMessage_{tr("Run a frequency analysis to populate this plot.")};
    std::vector<PlotSeries> series_;
    PlotAxis leftAxis_;
    PlotAxis rightAxis_;
    QRectF plotRect_;
    double xMinimum_{};
    double xMaximum_{};
    double selectedFrequencyMHz_{std::numeric_limits<double>::quiet_NaN()};
    double hoverFrequencyMHz_{std::numeric_limits<double>::quiet_NaN()};
    SwrScaleMode swrScaleMode_{SwrScaleMode::Logarithmic};
    PlotKind plotKind_{PlotKind::Swr};
    bool boundsValid_{};
    bool reserveRightAxis_{};
    bool compact_{};
    int hoveredSeries_{-1};
    int hoveredPoint_{-1};
    std::function<void(double)> xActivatedCallback_;
    std::function<void(double)> hoverCallback_;
    std::vector<MeasuredLegend> measuredLegend_;
    std::vector<QRectF> measuredLegendRects_;
    std::function<void()> measuredLegendClicked_;
};

CandidatePlotsView::CandidatePlotsView(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("optimizationCandidatePlots"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* instructions = new QLabel(tr(
        "Objective score and its weighted contributions by candidate. Lower is better; double-click a marker for frequency details."), this);
    instructions->setWordWrap(true);
    scorePlot_ = new SweepPlotWidget(this);
    scorePlot_->setObjectName(QStringLiteral("optimizationCandidateScorePlot"));
    scorePlot_->setXActivatedCallback([this](double value) {
        const auto candidate = std::ranges::find_if(candidates_, [value](const auto& point) {
            return std::abs(point.value - value) < 1.0e-9;
        });
        if (candidate != candidates_.end() && candidateActivatedCallback_)
            candidateActivatedCallback_(candidate->row);
    });
    layout->addWidget(instructions);
    layout->addWidget(scorePlot_, 1);
    clear();
}

void CandidatePlotsView::setCandidates(QString variableName, QString valueSuffix,
    const std::vector<CandidatePlotPoint>& candidates, int bestRow)
{
    candidates_ = candidates;
    std::ranges::sort(candidates_, {}, &CandidatePlotPoint::value);
    const auto scoreColor = palette().color(QPalette::Highlight);
    const auto swrColor = palette().color(QPalette::Link);
    const auto resistanceColor = palette().color(QPalette::Mid);
    const auto reactanceColor = palette().color(QPalette::Text);
    const auto gainColor = QColor(35, 150, 85);
    const auto frontToBackColor = QColor(185, 95, 25);
    const auto frontToRearColor = QColor(135, 75, 180);
    std::vector<PlotSeries> series{
        {tr("Objective"), {}, scoreColor, AxisSide::Left, {}},
        {tr("SWR contribution"), {}, swrColor, AxisSide::Left, {}},
        {tr("R contribution"), {}, resistanceColor, AxisSide::Left, {}},
        {tr("X contribution"), {}, reactanceColor, AxisSide::Left, {}},
        {tr("Gain contribution"), {}, gainColor, AxisSide::Left, {}},
        {tr("F/B contribution"), {}, frontToBackColor, AxisSide::Left, {}},
        {tr("F/R contribution"), {}, frontToRearColor, AxisSide::Left, {}},
    };
    std::optional<double> bestValue;
    for (const auto& candidate : candidates_) {
        series[0].points.emplace_back(candidate.value, candidate.evaluation.score);
        series[1].points.emplace_back(candidate.value, candidate.evaluation.swrComponent);
        series[2].points.emplace_back(candidate.value, candidate.evaluation.resistanceComponent);
        series[3].points.emplace_back(candidate.value, candidate.evaluation.reactanceComponent);
        series[4].points.emplace_back(candidate.value, candidate.evaluation.forwardGainComponent);
        series[5].points.emplace_back(candidate.value, candidate.evaluation.frontToBackComponent);
        series[6].points.emplace_back(candidate.value, candidate.evaluation.frontToRearComponent);
        if (candidate.row == bestRow) bestValue = candidate.value;
    }
    series.erase(std::remove_if(series.begin() + 1, series.end(), [](const auto& item) {
        return std::ranges::all_of(item.points, [](const auto& point) {
            return std::abs(point.y()) < 1.0e-15;
        });
    }), series.end());
    const auto xLabel = valueSuffix.isEmpty()
        ? variableName : tr("%1 (%2)").arg(variableName, valueSuffix.trimmed());
    scorePlot_->setLinearPlot(tr("Candidate Objective Breakdown"), xLabel,
        tr("Normalized Objective Score"), std::move(series), bestValue);
}

void CandidatePlotsView::clear()
{
    candidates_.clear();
    scorePlot_->setLinearPlot(tr("Candidate Objective Breakdown"), tr("Candidate Value"),
        tr("Normalized Objective Score"), {});
}

void CandidatePlotsView::setCandidateActivatedCallback(std::function<void(int)> callback)
{
    candidateActivatedCallback_ = std::move(callback);
}

SweepPlotsView::SweepPlotsView(QWidget* parent)
    : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    // The heading elides and its combos shrink rather than widen the view.
    auto* headingLabel = new ElidedLabel(tr("Frequency Sweep Plots"), this);
    auto font = headingLabel->font();
    font.setBold(true);
    font.setPointSize(font.pointSize() + 3);
    headingLabel->setFont(font);
    heading_ = new QWidget(this);
    auto* heading = new QHBoxLayout(heading_);
    heading->setContentsMargins(0, 0, 0, 0);
    heading->addWidget(headingLabel);
    heading->addStretch();
    referenceControl_ = new QCheckBox(tr("Show Compared Run"), this);
    referenceControl_->setObjectName(QStringLiteral("sweepShowReference"));
    referenceControl_->setChecked(false);
    referenceControl_->setEnabled(false);
    heading->addWidget(referenceControl_);
    heading->addSpacing(12);
    planeControl_ = new QComboBox(this);
    planeControl_->setObjectName(QStringLiteral("sweepPlane"));
    addShowAtItems(planeControl_);
    planeControl_->setVisible(false);
    heading->addWidget(planeControl_);
    measuredMenu_ = new MeasuredMenu(QStringLiteral("sweep"), this);
    heading->addWidget(measuredMenu_);
    heading->addWidget(new QLabel(tr("SWR scale:"), this));
    swrScaleControl_ = new QComboBox(this);
    swrScaleControl_->setObjectName(QStringLiteral("swrScaleControl"));
    swrScaleControl_->addItem(tr("Logarithmic"), static_cast<int>(SwrScaleMode::Logarithmic));
    swrScaleControl_->addItem(tr("Linear"), static_cast<int>(SwrScaleMode::Linear));
    swrScaleControl_->addItem(tr("Limit 1–3"), static_cast<int>(SwrScaleMode::LimitThree));
    swrScaleControl_->addItem(tr("Limit 1–5"), static_cast<int>(SwrScaleMode::LimitFive));
    heading->addWidget(swrScaleControl_);
    for (auto* box : {planeControl_, swrScaleControl_}) box->setMinimumWidth(48);
    summary_ = new QLabel(tr("Run an analysis to populate sweep plots."), this);
    summary_->setWordWrap(true);
    splitter_ = new QSplitter(Qt::Vertical, this);
    splitter_->setChildrenCollapsible(false);

    impedancePlot_ = new SweepPlotWidget(splitter_);
    impedancePlot_->setObjectName(QStringLiteral("impedanceSweepPlot"));
    impedancePlot_->setMinimumHeight(minimumSweepPlotHeight);

    swrPlot_ = new SweepPlotWidget(splitter_);
    swrPlot_->setObjectName(QStringLiteral("swrSweepPlot"));
    swrPlot_->setMinimumHeight(minimumSweepPlotHeight);
    swrPlot_->setReserveRightAxis(true);

    for (auto* plot : {impedancePlot_, swrPlot_}) {
        plot->setMeasuredLegendClickedCallback([this] {
            if (measured_.data && measuredActions_.setShown)
                measuredActions_.setShown(!measured_.shown);
        });
    }
    impedancePlot_->setHoverCallback([this](double frequencyMHz) {
        swrPlot_->setHoverFrequency(frequencyMHz);
    });
    swrPlot_->setHoverCallback([this](double frequencyMHz) {
        impedancePlot_->setHoverFrequency(frequencyMHz);
    });

    splitter_->addWidget(impedancePlot_);
    splitter_->addWidget(swrPlot_);
    splitter_->setStretchFactor(0, 1);
    splitter_->setStretchFactor(1, 1);
    layout->addWidget(heading_);
    layout->addWidget(summary_);
    layout->addWidget(splitter_, 1);

    QSettings settings;
    swrScaleControl_->setCurrentIndex(std::clamp(
        settings.value(QStringLiteral("results/swrScaleModeV2"), 0).toInt(), 0, 3));
    const auto applySwrScale = [this](int index) {
        const auto mode = static_cast<SwrScaleMode>(swrScaleControl_->itemData(index).toInt());
        swrPlot_->setSwrScaleMode(mode);
        QSettings{}.setValue(QStringLiteral("results/swrScaleModeV2"), index);
    };
    connect(swrScaleControl_, &QComboBox::currentIndexChanged, this, applySwrScale);
    connect(referenceControl_, &QCheckBox::toggled, this, [this] { refreshPlots(); });
    connect(planeControl_, &QComboBox::activated, this, [this] {
        if (planeChanged_)
            planeChanged_(static_cast<analysis::ReferencePlane>(planeControl_->currentData().toInt()),
                feed_.measuredAt);
    });
    applySwrScale(swrScaleControl_->currentIndex());
}

void SweepPlotsView::setResults(ResultData::Pointer data, const QString& runDirectory)
{
    data_ = std::move(data);
    if (data_) referenceImpedanceOhms_ = data_->result().referenceImpedanceOhms;
    runDirectory_ = runDirectory;
    refreshPlots();
}

void SweepPlotsView::setReferenceResults(ResultData::Pointer data, QString label)
{
    referenceData_ = std::move(data);
    referenceLabel_ = std::move(label);
    referenceControl_->setEnabled(referenceData_ != nullptr);
    refreshPlots();
}

void SweepPlotsView::clearReferenceResults()
{
    referenceData_.reset();
    referenceLabel_.clear();
    referenceControl_->setEnabled(false);
    refreshPlots();
}

void SweepPlotsView::setReferenceVisible(bool visible)
{
    referenceControl_->setChecked(visible);
}

void SweepPlotsView::setMeasured(const MeasuredState& measured)
{
    measured_ = measured;
    measuredMenu_->setState(measured_, feed_);
    if (data_) refreshPlots();
}

void SweepPlotsView::setMeasuredActions(MeasuredActions actions)
{
    measuredActions_ = actions;
    measuredMenu_->setActions(std::move(actions));
}

void SweepPlotsView::setReferenceControlVisible(bool visible)
{
    referenceControl_->setVisible(visible);
}

void SweepPlotsView::setReferenceImpedance(double ohms)
{
    referenceImpedanceOhms_ = ohms;
    if (data_) refreshPlots();
}

void SweepPlotsView::setFeedPlanes(analysis::FeedPlanes planes)
{
    feed_ = std::move(planes);
    measuredMenu_->setState(measured_, feed_);
    planeControl_->setCurrentIndex(planeControl_->findData(static_cast<int>(feed_.shown)));
    planeControl_->setVisible(feed_.hasChain());
    if (data_) refreshPlots();
}

void SweepPlotsView::setPlaneChangedCallback(
    std::function<void(analysis::ReferencePlane, analysis::ReferencePlane)> callback)
{
    planeChanged_ = std::move(callback);
}

void SweepPlotsView::setCompact(bool compact)
{
    heading_->setVisible(!compact);
    summary_->setVisible(!compact);
    impedancePlot_->setVisible(!compact);
    swrPlot_->setReserveRightAxis(!compact);
    swrPlot_->setCompact(compact);
    if (!compact) swrPlot_->setMinimumHeight(minimumSweepPlotHeight);
    const auto margin = compact ? 0 : 8;
    layout()->setContentsMargins(margin, margin, margin, margin);
}

void SweepPlotsView::setFrequencyActivatedCallback(std::function<void(double)> callback)
{
    impedancePlot_->setXActivatedCallback(callback);
    swrPlot_->setXActivatedCallback(std::move(callback));
}

void SweepPlotsView::configureForCompactReview()
{
    setReferenceVisible(true);
    layout()->setContentsMargins(4, 4, 4, 4);
    layout()->setSpacing(4);
    splitter_->insertWidget(0, swrPlot_);
}

void SweepPlotsView::refreshPlots()
{
    if (!data_) {
        impedancePlot_->setImpedancePlot({});
        swrPlot_->setSwrPlot(tr("SWR"), {});
        summary_->setText(tr("No analysis results are loaded."));
        return;
    }

    std::map<std::pair<int, int>, std::vector<analysis::FeedpointResult>> feedpoints;
    const auto& result = data_->result();
    // At the radio, only the source the chain feeds, its impedances moved through the chain.
    const auto fed = feed_.atRadio() ? analysis::fedSource(*feed_.chain, result.feedpoints)
                                     : std::nullopt;
    for (const auto& feedpoint : result.feedpoints) {
        if (!fed || *fed == std::pair{feedpoint.wireTag, feedpoint.segment})
            feedpoints[{feedpoint.wireTag, feedpoint.segment}].push_back(feedpoint);
    }
    const auto atPlane = [this](analysis::FeedpointResult point) -> std::optional<analysis::FeedpointResult> {
        const auto impedance = feed_.model(point.frequencyMHz, referenceImpedanceOhms_, point.impedance);
        if (!impedance) return std::nullopt;
        point.impedance = *impedance;
        return point;
    };
    const auto plane = feed_.atRadio() ? tr(" at radio") : QString{};

    std::vector<PlotSeries> impedanceSeries;
    std::vector<PlotSeries> swrSeries;
    const auto resistanceBase = palette().color(QPalette::Highlight);
    const auto reactanceBase = palette().color(QPalette::Link);
    auto colorIndex = 0;
    for (auto& [source, points] : feedpoints) {
        std::ranges::sort(points, {}, &analysis::FeedpointResult::frequencyMHz);
        const auto colorOffset = colorIndex * 18;
        PlotSeries resistance{tr("R W%1:S%2").arg(source.first).arg(source.second), tr("Ω"),
            resistanceBase.lighter(100 + colorOffset), AxisSide::Left, {}};
        PlotSeries reactance{tr("X W%1:S%2").arg(source.first).arg(source.second), tr("Ω"),
            reactanceBase.lighter(100 + colorOffset), AxisSide::Right, {}};
        const auto swrUnit = tr("(Z0 %1)").arg(
            formatReferenceImpedance(referenceImpedanceOhms_));
        PlotSeries swr{tr("SWR W%1:S%2").arg(source.first).arg(source.second), swrUnit,
            resistanceBase.lighter(100 + colorOffset), AxisSide::Left, {}};

        if (referenceData_ && referenceControl_->isChecked()) {
            auto referenceResistanceColor = resistance.color;
            auto referenceReactanceColor = reactance.color;
            referenceResistanceColor.setAlpha(105);
            referenceReactanceColor.setAlpha(105);
            PlotSeries referenceResistance{
                tr("Compared R W%1:S%2").arg(source.first).arg(source.second), tr("Ω"), referenceResistanceColor,
                AxisSide::Left, {}, Qt::DashLine, false, true};
            PlotSeries referenceReactance{
                tr("Compared X W%1:S%2").arg(source.first).arg(source.second), tr("Ω"), referenceReactanceColor,
                AxisSide::Right, {}, Qt::DashLine, false, true};
            PlotSeries referenceSwr{
                tr("Compared SWR W%1:S%2").arg(source.first).arg(source.second), swrUnit,
                referenceResistanceColor,
                AxisSide::Left, {}, Qt::DashLine, false, true};
            for (const auto& matched : analysis::matchingReferenceFeedpoints(
                     points, referenceData_->result().feedpoints)) {
                // Through the current chain, so the antennas compare, not the feedlines.
                const auto moved = atPlane(matched);
                if (!moved) continue;
                const auto& referencePoint = *moved;
                referenceResistance.points.emplace_back(referencePoint.frequencyMHz,
                    referencePoint.impedance.real());
                referenceReactance.points.emplace_back(referencePoint.frequencyMHz,
                    referencePoint.impedance.imag());
                // The overlay's SWR uses the current Z0 so both curves share one reference.
                referenceSwr.points.emplace_back(referencePoint.frequencyMHz,
                    analysis::standingWaveRatio(referencePoint.impedance,
                        referenceImpedanceOhms_));
            }
            if (!referenceResistance.points.empty()) {
                std::ranges::sort(referenceResistance.points, {}, &QPointF::x);
                std::ranges::sort(referenceReactance.points, {}, &QPointF::x);
                impedanceSeries.push_back(std::move(referenceResistance));
                impedanceSeries.push_back(std::move(referenceReactance));
            }
            if (!referenceSwr.points.empty()) {
                std::ranges::sort(referenceSwr.points, {}, &QPointF::x);
                swrSeries.push_back(std::move(referenceSwr));
            }
        }
        for (const auto& feedpoint : points) {
            const auto moved = atPlane(feedpoint);
            if (!moved) continue;
            const auto& point = *moved;
            resistance.points.emplace_back(point.frequencyMHz, point.impedance.real());
            reactance.points.emplace_back(point.frequencyMHz, point.impedance.imag());
            swr.points.emplace_back(point.frequencyMHz,
                analysis::standingWaveRatio(point.impedance, referenceImpedanceOhms_));
        }
        impedanceSeries.push_back(std::move(resistance));
        impedanceSeries.push_back(std::move(reactance));
        swrSeries.push_back(std::move(swr));
        ++colorIndex;
    }
    // The measured R, X and SWR within the model's frequencies: a wide analyzer sweep would
    // squash the model's curve. The Smith chart shows the whole file. Each trace breaks where
    // samples were dropped, or could not be moved through the feed system.
    const auto shownAs = measuredShownAs(measured_, feed_);
    const auto estimate = shownAs.estimate
        ? QStringLiteral(" · ") + measuredEstimateText() : QString{};
    // The SWR plot has one measured entry; the impedance plot one each for R (dash-dot) and
    // X (dotted), drawn the same way as their traces so the two can be told apart.
    std::vector<MeasuredLegend> swrMeasuredLegend;
    std::vector<MeasuredLegend> impedanceMeasuredLegend;
    if (measured_.data) {
        const auto& name = measured_.data->name;
        const auto toolTip = shownAs.feedChanged ? measuredFeedChangedText() : QString{};
        swrMeasuredLegend.push_back({name + estimate, measuredTraceColor(), measured_.shown,
            toolTip, Qt::DashDotLine});
        impedanceMeasuredLegend.push_back({tr("%1 R%2").arg(name, estimate),
            measuredTraceColor(), measured_.shown, toolTip, Qt::DashDotLine});
        impedanceMeasuredLegend.push_back({tr("%1 X%2").arg(name, estimate),
            measuredTraceColor(), measured_.shown, toolTip, Qt::DotLine});
    }
    auto measuredDrawn = 0;
    if (measured_.visible() && !result.feedpoints.empty()) {
        const auto [lowest, highest] = std::ranges::minmax(result.feedpoints | std::views::transform(
            &analysis::FeedpointResult::frequencyMHz));
        const auto& name = measured_.data->name;
        const auto color = measuredTraceColor();
        PlotSeries measuredSwr{tr("Measured %1%2").arg(name, estimate),
            tr("(Z0 %1)").arg(formatReferenceImpedance(referenceImpedanceOhms_)),
            color, AxisSide::Left, {}, Qt::DashDotLine, false, false, true};
        PlotSeries measuredResistance{tr("Measured R %1%2").arg(name, estimate), tr("Ω"),
            color, AxisSide::Left, {}, Qt::DashDotLine, false, false, true};
        PlotSeries measuredReactance{tr("Measured X %1%2").arg(name, estimate), tr("Ω"),
            color, AxisSide::Right, {}, Qt::DotLine, false, false, true};
        auto gap = false;
        for (const auto& point : measured_.data->points) {
            if ((point.frequencyMHz < lowest && !nearlyEqual(point.frequencyMHz, lowest))
                || (point.frequencyMHz > highest && !nearlyEqual(point.frequencyMHz, highest)))
                continue;
            gap = gap || point.gapBefore;
            const auto impedance = feed_.measured(point.frequencyMHz, referenceImpedanceOhms_,
                point.impedance);
            if (!impedance) {
                gap = true;
                continue;
            }
            if (gap && !measuredSwr.points.empty()) {
                for (auto* series : {&measuredSwr, &measuredResistance, &measuredReactance})
                    series->breaksBefore.push_back(series->points.size());
            }
            gap = false;
            measuredSwr.points.emplace_back(point.frequencyMHz,
                analysis::standingWaveRatio(*impedance, referenceImpedanceOhms_));
            measuredResistance.points.emplace_back(point.frequencyMHz, impedance->real());
            measuredReactance.points.emplace_back(point.frequencyMHz, impedance->imag());
        }
        measuredDrawn = static_cast<int>(measuredSwr.points.size());
        if (!measuredSwr.points.empty()) {
            swrSeries.insert(swrSeries.begin(), std::move(measuredSwr));
            impedanceSeries.insert(impedanceSeries.begin(), std::move(measuredReactance));
            impedanceSeries.insert(impedanceSeries.begin(), std::move(measuredResistance));
        }
    }
    impedancePlot_->setMeasuredLegend(std::move(impedanceMeasuredLegend));
    swrPlot_->setMeasuredLegend(std::move(swrMeasuredLegend));
    std::ranges::stable_partition(impedanceSeries,
        [](const auto& series) { return series.reference; });
    std::ranges::stable_partition(swrSeries,
        [](const auto& series) { return series.reference; });
    impedancePlot_->setImpedancePlot(std::move(impedanceSeries), feed_.atRadio());
    const auto referenceImpedance = formatReferenceImpedance(referenceImpedanceOhms_);
    swrPlot_->setSwrPlot(tr("SWR%1 (%2)").arg(plane, referenceImpedance), std::move(swrSeries),
        referenceImpedance + (feed_.atRadio() ? tr(" · at radio") : QString{}));
    const auto referenceNote = referenceData_ && referenceControl_->isChecked()
        ? nearlyEqual(referenceImpedanceOhms_,
                referenceData_->result().referenceImpedanceOhms)
            ? tr(" Compared run %1 is shown dashed.").arg(referenceLabel_)
            : tr(" Compared run %1 is shown dashed; its SWR is recomputed for Z0 %2 "
                 "(run used %3).").arg(referenceLabel_, referenceImpedance,
                    formatReferenceImpedance(referenceData_->result().referenceImpedanceOhms))
        : QString{};
    QString measuredNote;
    if (measured_.data && !measured_.shown) {
        measuredNote = tr(" Measured %1 is hidden.").arg(measured_.data->name);
    } else if (measured_.data) {
        measuredNote = measuredDrawn > 0
            ? tr(" Measured %1 is shown dash-dot within the model's frequencies.")
                  .arg(measured_.data->name)
            : tr(" Measured %1 has no samples within the model's frequencies.")
                  .arg(measured_.data->name);
        if (shownAs.estimate) measuredNote += QStringLiteral(" (") + measuredEstimateText()
            + QStringLiteral(")");
        if (shownAs.feedChanged) measuredNote += QStringLiteral(" ") + measuredFeedChangedText()
            + QStringLiteral(".");
    }
    summary_->setToolTip(shownAs.estimate && measured_.shown
            ? tr("Measured %1: %2.").arg(measured_.data->name, measuredEstimateText())
                + (shownAs.feedChanged ? QStringLiteral("\n") + measuredFeedChangedToolTip()
                                       : QString{})
            : QString{});
    summary_->setText(result.feedpoints.empty()
            ? tr("No supported feedpoint results were found in %1.").arg(runDirectory_)
            : tr("%1 result point(s) from %2. SWR reference Z0 %3. Hover a marker for exact "
                 "engineering values.")
                .arg(result.feedpoints.size()).arg(runDirectory_).arg(referenceImpedance)
                + referenceNote + measuredNote
                + (feed_.atRadio() ? tr(" Shown at the radio through the feed system, compared run "
                                        "and measured file included.")
                                   : QString{}));
}

void SweepPlotsView::setSelectedFrequency(double frequencyMHz)
{
    impedancePlot_->setSelectedFrequency(frequencyMHz);
    swrPlot_->setSelectedFrequency(frequencyMHz);
}

DirectionalMetricsView::DirectionalMetricsView(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("optimizationCandidateDirectionalPlots"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    summary_ = new QLabel(tr("No directional objective data are available."), this);
    summary_->setWordWrap(true);
    plot_ = new SweepPlotWidget(this);
    plot_->setObjectName(QStringLiteral("directionalMetricsPlot"));
    plot_->setEmptyMessage(tr(
        "No directional frequency metrics are available for this selection."));
    layout->addWidget(summary_);
    layout->addWidget(plot_, 1);
    setResults({});
}

void DirectionalMetricsView::setResults(
    const analysis::OptimizationObjectiveResult& result)
{
    std::vector<DirectionalPlotPoint> metrics;
    metrics.reserve(result.frequencyMetrics.size());
    for (const auto& value : result.frequencyMetrics) {
        metrics.push_back({value.frequencyMHz, value.forwardGainDb,
            value.frontToBackDb, value.frontToRearDb});
    }
    setMetrics(metrics);
}

void DirectionalMetricsView::setReferenceResults(
    const analysis::OptimizationObjectiveResult& result, QString label)
{
    std::vector<DirectionalPlotPoint> metrics;
    metrics.reserve(result.frequencyMetrics.size());
    for (const auto& value : result.frequencyMetrics) {
        metrics.push_back({value.frequencyMHz, value.forwardGainDb,
            value.frontToBackDb, value.frontToRearDb});
    }
    setReferenceMetrics(metrics, std::move(label));
}

void DirectionalMetricsView::setMetrics(
    const std::vector<DirectionalPlotPoint>& metrics)
{
    metrics_ = metrics;
    refresh();
}

void DirectionalMetricsView::setReferenceMetrics(
    const std::vector<DirectionalPlotPoint>& metrics, QString label)
{
    referenceMetrics_ = metrics;
    referenceLabel_ = std::move(label);
    refresh();
}

void DirectionalMetricsView::clearReferenceMetrics()
{
    referenceMetrics_.clear();
    referenceLabel_.clear();
    refresh();
}

void DirectionalMetricsView::refresh()
{
    std::vector<PlotSeries> series;
    const auto appendSeries = [&series](const auto& metrics, QString name, QString unit,
                                  QColor color, Qt::PenStyle lineStyle, bool reference,
                                  auto member) {
        PlotSeries item{std::move(name), std::move(unit), std::move(color),
            AxisSide::Left, {}, lineStyle, !reference, reference};
        for (const auto& point : metrics) {
            const auto& value = point.*member;
            if (value) item.points.emplace_back(point.frequencyMHz, *value);
        }
        if (!item.points.empty()) series.push_back(std::move(item));
    };
    if (!referenceMetrics_.empty()) {
        appendSeries(referenceMetrics_, tr("Compared Gain — %1").arg(referenceLabel_),
            tr("dBi"), QColor(35, 150, 85, 110), Qt::DashLine, true,
            &DirectionalPlotPoint::forwardGainDb);
        appendSeries(referenceMetrics_, tr("Compared F/B — %1").arg(referenceLabel_),
            tr("dB"), QColor(220, 50, 45, 110), Qt::DashLine, true,
            &DirectionalPlotPoint::frontToBackDb);
        appendSeries(referenceMetrics_, tr("Compared F/R — %1").arg(referenceLabel_),
            tr("dB"), QColor(135, 75, 180, 110), Qt::DashLine, true,
            &DirectionalPlotPoint::frontToRearDb);
    }
    appendSeries(metrics_, tr("Forward Gain"), tr("dBi"), QColor(35, 150, 85), Qt::SolidLine, false,
        &DirectionalPlotPoint::forwardGainDb);
    appendSeries(metrics_, tr("F/B"), tr("dB"), QColor(220, 50, 45), Qt::SolidLine, false,
        &DirectionalPlotPoint::frontToBackDb);
    appendSeries(metrics_, tr("F/R"), tr("dB"), QColor(135, 75, 180), Qt::DashLine, false,
        &DirectionalPlotPoint::frontToRearDb);
    plot_->setLinearPlot(tr("Directional vs Frequency"), tr("Frequency (MHz)"),
        tr("Gain / Ratio (dB)"), std::move(series));

    QStringList summaries;
    const auto appendSummary = [&summaries, this](const QString& name,
                                   const QString& unit, auto member) {
        std::vector<std::pair<double, double>> values;
        for (const auto& point : metrics_) {
            const auto& value = point.*member;
            if (value) values.emplace_back(point.frequencyMHz, *value);
        }
        if (values.empty()) return;
        const auto minimum = std::ranges::min_element(
            values, {}, &std::pair<double, double>::second);
        const auto maximum = std::ranges::max_element(
            values, {}, &std::pair<double, double>::second);
        auto total = 0.0;
        for (const auto& entry : values) total += entry.second;
        summaries.append(QObject::tr(
            "%1: min %2 %3 at %4 MHz · average %5 %3 · max %6 %3 at %7 MHz")
            .arg(name, formatDecimal(minimum->second), unit,
                formatDecimal(minimum->first),
                formatDecimal(total / static_cast<double>(values.size())),
                formatDecimal(maximum->second), formatDecimal(maximum->first)));
    };
    appendSummary(tr("Gain"), tr("dBi"),
        &DirectionalPlotPoint::forwardGainDb);
    appendSummary(tr("F/B"), tr("dB"),
        &DirectionalPlotPoint::frontToBackDb);
    appendSummary(tr("F/R"), tr("dB"),
        &DirectionalPlotPoint::frontToRearDb);
    auto summary = summaries.isEmpty()
        ? tr("No directional objective data are available for this candidate.")
        : summaries.join(QStringLiteral("\n"));
    if (!referenceMetrics_.empty())
        summary += tr("\nCompared run %1 is shown dashed.").arg(referenceLabel_);
    summary_->setText(summary);
}

void DirectionalMetricsView::setSelectedFrequency(double frequencyMHz)
{
    plot_->setSelectedFrequency(frequencyMHz);
}

void DirectionalMetricsView::setFrequencyActivatedCallback(std::function<void(double)> callback)
{
    plot_->setXActivatedCallback(std::move(callback));
}

}
