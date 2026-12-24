#pragma once

#include "analysis/FrequencyBands.h"
#include "analysis/SmithChart.h"
#include "ui/analysis/ChainEdit.h"

#include <QColor>
#include <QPixmap>
#include <QString>
#include <QVariantList>
#include <QWidget>

#include <complex>
#include <functional>
#include <optional>
#include <vector>

class QPainter;

namespace necwb::ui {

struct SmithPoint {
    double frequencyMHz{};
    std::complex<double> impedance;
    // The feed chain's loss there, read out when a chain is set.
    std::optional<double> chainLossDb;
};

struct SmithTrace {
    QString name;
    QColor color;
    std::vector<SmithPoint> points;
    bool reference{};
    // The measured .s1p file: read out on hover and at the nearest point to At:, never
    // selected, since its frequencies are not the model's. Its points are in ascending
    // frequency, as the file's are.
    bool measured{};
};

struct SmithLivePoint {
    int trace{};
    SmithPoint point;
};

// One part's impedance path at At:, from the feedpoint toward the radio.
struct SmithPathPart {
    std::vector<std::complex<double>> impedances;
    // Its label as the Feed page lists it (L1, B2), for a part; empty for a slice of the line.
    QString label;
    // A matching part: its end can be dragged to change its value.
    bool draggable{};
    // Selected on the Feed page: the part, or every slice of the main line. Drawn heavier.
    bool selected{};
};

// Draws the Smith chart, its traces and the readout, and hit-tests hover and clicks. Only the
// points within the frequency range are drawn and picked; At: is read out wherever it is. The
// wheel zooms about the pointer, a drag from empty chart pans, and a double-click fits.
class SmithChartWidget final : public QWidget {
public:
    explicit SmithChartWidget(QWidget* parent = nullptr);

    // The plane names where the impedances are read, in the title; empty for the feedpoint.
    void setTraces(std::vector<SmithTrace> traces, std::vector<SmithLivePoint> live,
        double referenceImpedanceOhms, const QString& plane = {});
    // Nothing: every frequency.
    void setRange(std::optional<analysis::FrequencySpan> range);
    [[nodiscard]] auto range() const -> std::optional<analysis::FrequencySpan> { return range_; }
    void setSelectedFrequency(double frequencyMHz);
    void setSwrCircle(double swr);
    void setFrequencyActivatedCallback(std::function<void(double)> callback);
    // The feed chain's path at At:, part by part; empty for none.
    void setPath(std::vector<SmithPathPart> path);
    // Called while a matching part's end is dragged: its index in the path, the impedance the
    // end is dragged to, and how far the drag has got. The end keeps the offset at which it was
    // gripped; back within the drag distance of the press there is no impedance, for the part
    // as it was. A press on a handle starts nothing until the pointer has moved the drag
    // distance, so a click changes nothing. Escape cancels a drag under way, as does losing the
    // mouse before the release: the window deactivated, the chart hidden, or a move with the
    // button no longer held.
    void setPathDraggedCallback(
        std::function<void(int, std::optional<std::complex<double>>, ChainEditStage)> callback);
    // Frames the points in range, once they are known: at the next paint.
    void fitView();
    // Fit, or the whole chart when the view is already fitted.
    void toggleFit();
    void showWholeChart();
    // The chart as exported, at its zoom: the last full run, without the live points or the
    // pointer.
    [[nodiscard]] auto exportImage() -> QPixmap;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    // While a handle is pressed, Escape is the drag's alone: it cancels it, and neither a
    // shortcut nor the focused field sees it.
    auto eventFilter(QObject* watched, QEvent* event) -> bool override;

private:
    struct ReadoutEntry {
        QString label;
        SmithPoint point;
    };

    void filter();
    // Ends a press on a handle, and the drag if one started: what it reports is up to the caller.
    auto endPress() -> std::optional<int>;
    // Ends a press on a handle, cancelling the drag if one started.
    void cancelPress();
    // Where a drag to a position takes the pressed part's end: nothing back at the press.
    [[nodiscard]] auto dragTarget(QPointF position) const -> std::optional<std::complex<double>>;
    // The fitted view of the points in range, worked out once after they change.
    [[nodiscard]] auto fittedView() const -> analysis::SmithView;
    [[nodiscard]] auto computeFittedView() const -> analysis::SmithView;
    void layoutChart();
    [[nodiscard]] auto pixelsPerUnit() const -> double;
    [[nodiscard]] auto toScreen(std::complex<double> reflection) const -> QPointF;
    [[nodiscard]] auto fromScreen(QPointF position) const -> std::complex<double>;
    [[nodiscard]] auto reflectionOf(const SmithPoint& point, bool* outside = nullptr) const
        -> std::optional<std::complex<double>>;
    [[nodiscard]] auto place(const SmithPoint& point, bool* outside = nullptr) const
        -> std::optional<QPointF>;
    [[nodiscard]] auto circleRect(const analysis::SmithCircle& circle) const -> QRectF;
    [[nodiscard]] auto smallFont() const -> QFont;
    [[nodiscard]] auto inRange(double frequencyMHz) const -> bool;
    void drawGrid(QPainter& painter);
    void drawSwrCircle(QPainter& painter);
    auto drawTrace(QPainter& painter, const SmithTrace& trace) -> int;
    void drawEnds(QPainter& painter, const SmithTrace& trace, const std::vector<QPointF>& placed);
    void drawLonePoints(QPainter& painter);
    [[nodiscard]] auto nearestMeasured(const SmithTrace& trace) const -> const SmithPoint*;
    void drawMeasuredMarker(QPainter& painter);
    void drawSelectedMarkers(QPainter& painter);
    void drawLivePoints(QPainter& painter);
    void drawPath(QPainter& painter);
    // The draggable part whose end is within reach of a position.
    [[nodiscard]] auto pathHandleAt(QPointF position) -> std::optional<int>;
    [[nodiscard]] auto impedanceAt(QPointF position) const -> std::optional<std::complex<double>>;
    void drawHovered(QPainter& painter);
    void drawTitleAndLegend(QPainter& painter);
    [[nodiscard]] auto readoutEntries() const -> std::vector<ReadoutEntry>;
    void drawReadout(QPainter& painter);
    void drawNote(QPainter& painter, int clipped);
    [[nodiscard]] auto nearestPoint(QPointF position, bool hovering) -> std::optional<SmithPoint>;
    void setProperties();

    // Every point given, and the ones in range, trace for trace.
    std::vector<SmithTrace> traces_;
    std::vector<SmithLivePoint> live_;
    std::vector<SmithTrace> shown_;
    std::vector<SmithLivePoint> shownLive_;
    std::optional<analysis::FrequencySpan> range_;
    double z0_{50.0};
    double selectedFrequencyMHz_;
    double swrCircle_{2.0};
    QString title_;
    QPointF center_;
    // The unit circle's radius in pixels at the whole chart.
    double radius_{100.0};
    analysis::SmithView view_;
    mutable std::optional<analysis::SmithView> fitted_;
    bool fitPending_{};
    std::optional<QPointF> panFrom_;
    std::optional<SmithPoint> hovered_;
    int hoveredTrace_{-1};
    int hitTrace_{-1};
    QStringList endLabels_;
    QVariantList endLabelPositions_;
    std::function<void(double)> activated_;
    std::vector<SmithPathPart> path_;
    // A handle pressed, and where, until the pointer moves far enough to drag it.
    std::optional<std::pair<int, QPointF>> pressedHandle_;
    // From the press to the handle's centre, kept while dragging.
    QPointF grip_;
    std::optional<int> dragPart_;
    std::function<void(int, std::optional<std::complex<double>>, ChainEditStage)> pathDragged_;
};

}
