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
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

class QFontMetricsF;
class QPainter;

namespace necwb::ui {

struct SmithPoint {
    double frequencyMHz{};
    std::complex<double> impedance;
    // The feed chain's loss there, read out when a chain is set.
    std::optional<double> chainLossDb;
    // The line does not join this point to the one before: samples were dropped between them.
    bool breakBefore{};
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
    // The measured file's: what the legend and the readout add to its name ("estimate: …"),
    // and a warning line for the readout with its tooltip.
    QString note{};
    QString warning{};
    QString warningToolTip{};
    // The measured file's: frequencies of its samples not on the trace (dropped, or not moved
    // through the feed system), ascending. A readout nearer one of them than a sample has no
    // measurement.
    std::vector<double> holesMHz{};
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
    // A matching part: its end can be dragged to change its value, once it is selected.
    bool draggable{};
    // Selected on the Feed page or the chart: the part, or every slice of the main line. Drawn
    // heavier; only the selected part shows its handles.
    bool selected{};
    // A part along the main line that can be moved along it: its start can be dragged, once it
    // is selected. The main line's name, for the tooltip.
    bool positionDraggable{};
    QString lineName;
    // How far Γ moves over half a wavelength there: too little to see on screen, and the line
    // is matched there, so its position is set on the Feed page instead.
    double positionSpan{};
    // Its family's colour and line style (ui/analysis/FeedPartStyle).
    QColor color;
    Qt::PenStyle style{Qt::SolidLine};
    // What the tooltip says over it: what it is, where, and which way (antenna → radio).
    QString tip;
};

// The selected part's line in the readout: the impedance going in on its antenna side, coming
// out on its radio side, and the power it loses there.
struct SmithPartReadout {
    QString label;
    std::complex<double> in;
    std::complex<double> out;
    std::optional<double> lossDb;
};

// Draws the Smith chart, its traces and the readout, and hit-tests hover and clicks. Only the
// points within the frequency range are drawn and picked; At: is read out wherever it is. The
// wheel zooms about the pointer, a drag from empty chart pans, and a double-click fits.
class SmithChartWidget final : public QWidget {
public:
    // Lines broken at spaces to fit a width, continuations indented by two spaces. A word
    // too long for the width alone is cut with …; every line returned fits the width.
    [[nodiscard]] static auto wrapLines(const QStringList& lines, const QFontMetricsF& metrics,
        double width) -> QStringList;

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
    // The feed chain's path at At:, part by part; empty for none. Complete when it reaches the
    // radio: only then is its end marked RADIO.
    void setPath(std::vector<SmithPathPart> path, bool complete = true);
    // The parts (by their index in the path) drawn highlighted, as the network strip hovers
    // them; empty for none.
    void setHighlightedParts(std::vector<int> parts);
    // The selected part's line in the readout; nothing for none.
    void setPartReadout(std::optional<SmithPartReadout> readout);
    // The legend's line for the path ("feed system at 14.100 MHz"); empty for none. With it, the
    // legend names every trace, so the swept curve and the path are told apart.
    void setPathLegend(const QString& text);
    // Called with the part (by its index in the path) the pointer comes over, and with nothing
    // when it leaves the path; it changes nothing else.
    void setPathHoveredCallback(std::function<void(std::optional<int>)> callback);
    // A small note inside the chart, clear of the readout and the markers, with a button that
    // closes it; empty for none. Called when it is closed.
    void setHint(const QString& text);
    void setHintClosedCallback(std::function<void()> callback);
    // Called while a handle of the selected part is dragged: the part's index in the path, the
    // handle, the impedance the handle is dragged to, and how far the drag has got. The handle
    // keeps the offset at which it was gripped; back within the drag distance of the press there
    // is no impedance, for the part as it was. A press on a handle starts nothing until the
    // pointer has moved the drag distance, so a click changes nothing. Escape cancels a drag
    // under way, as does losing the mouse before the release: the window deactivated, the chart
    // hidden, or a move with the button no longer held. Where the value and position handles
    // overlap the value's wins a press, and Shift picks the position's.
    void setPathDraggedCallback(
        std::function<void(int, PathHandle, std::optional<std::complex<double>>, ChainEditStage)>
            callback);
    // Called with the part (by its index in the path) clicked on its path or label, which
    // selects it; repeated clicks where parts overlap go through them in turn. Nothing when
    // Escape clears the selection, with no drag under way. A click changes nothing else.
    void setPathClickedCallback(std::function<void(std::optional<int>)> callback);
    // Whether a part or the main line is selected: Escape then clears it rather than leave the
    // view.
    void setHasSelection(bool selected);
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
    void resizeEvent(QResizeEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    // Escape is taken from the view's Back shortcut while something is selected; the tooltip
    // names the handle under the pointer.
    auto event(QEvent* event) -> bool override;
    // While a handle is pressed, Escape is the drag's alone: it cancels it, and neither a
    // shortcut nor the focused field sees it.
    auto eventFilter(QObject* watched, QEvent* event) -> bool override;

private:
    struct ReadoutEntry {
        QString label;
        SmithPoint point;
        // The measured file's: its sample nearest At:, how far from At: it is, whether it stands
        // for At: at all (analysis::measuredSampleNear), and the trace's note and warning.
        bool measured{};
        bool covered{true};
        double deltaMHz{};
        QString note{};
        QString warning{};
    };

    // A handle of the selected part: which, and whether it can be dragged (a position on a line
    // matched there cannot).
    struct HandleHit {
        int part{};
        PathHandle handle{PathHandle::Value};
        bool enabled{true};
    };
    struct PressedHandle {
        int part{};
        PathHandle handle{PathHandle::Value};
        QPointF at;
    };

    void filter();
    // Ends a press on a handle, and the drag if one started: what it reports is up to the caller.
    auto endPress() -> std::optional<PressedHandle>;
    // Ends a press on a handle, cancelling the drag if one started.
    void cancelPress();
    // Where a drag to a position takes the pressed part's end: nothing back at the press.
    [[nodiscard]] auto dragTarget(QPointF position) const -> std::optional<std::complex<double>>;
    // The fitted view of the points in range, worked out once after they change.
    [[nodiscard]] auto fittedView() const -> analysis::SmithView;
    [[nodiscard]] auto computeFittedView() const -> analysis::SmithView;
    // Where the chart is drawn, and the room kept for the readout beside it or above it, so the
    // readout never covers a trace, a path or a marker.
    void layoutChart();
    // The readout's lines: the point under the pointer, else At:, and the selected part's.
    [[nodiscard]] auto readoutLines(bool hovering) const -> QStringList;
    // Every marker drawn, on screen: ANT, RADIO, the At: rings, the sweep's start and end, the
    // measured diamond, the live points; what the legend and the hint keep clear of.
    [[nodiscard]] auto markerPoints() const -> std::vector<QPointF>;
    // The legend's lines (sample style, colour, text).
    struct LegendLine {
        QString text;
        QColor color;
        Qt::PenStyle style{Qt::SolidLine};
        bool path{};
        bool live{};
    };
    [[nodiscard]] auto legendLines() const -> std::vector<LegendLine>;
    // A box of this size in a corner of the chart clear of the markers and of what to avoid.
    [[nodiscard]] auto freeCorner(QSizeF size, const std::vector<QRectF>& avoid) const -> QRectF;
    [[nodiscard]] auto legendRect() const -> QRectF;
    void placeHint();
    // The ANT and RADIO word boxes, apart from each other.
    struct EndLabels {
        std::optional<QPointF> ant;
        std::optional<QPointF> radio;
        QRectF antBox;
        QRectF radioBox;
    };
    [[nodiscard]] auto endLabels() const -> EndLabels;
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
    // The measured sample that stands for At: (nothing where none does: outside the file, or in
    // a hole of it), and how far it is from At:.
    [[nodiscard]] auto nearestMeasured(const SmithTrace& trace, double* deltaMHz = nullptr,
        bool* covered = nullptr) const -> const SmithPoint*;
    void drawMeasuredMarker(QPainter& painter);
    void drawSelectedMarkers(QPainter& painter);
    void drawLivePoints(QPainter& painter);
    void drawPath(QPainter& painter);
    // The selected part's handles: where each is on screen, if shown.
    [[nodiscard]] auto valueHandle(int part) const -> std::optional<QPointF>;
    [[nodiscard]] auto positionHandle(int part) const -> std::optional<QPointF>;
    [[nodiscard]] auto positionEnabled(int part) const -> bool;
    // The selected part's handle within reach of a position: the value's where both are, the
    // position's with Shift.
    [[nodiscard]] auto handleAt(QPointF position, Qt::KeyboardModifiers modifiers)
        -> std::optional<HandleHit>;
    // What the cursor and tooltip say over a position: the handle under it, or nothing.
    [[nodiscard]] auto handleTip(QPointF position) -> QString;
    // The parts whose path or label is within reach of a position, nearest first.
    [[nodiscard]] auto partsAt(QPointF position) -> std::vector<int>;
    [[nodiscard]] auto pathPolygon(int part) const -> QPolygonF;
    // Each part's label box, placed beside its path clear of the labels before it where it can
    // be; an empty box for a part without a label or a path to draw.
    [[nodiscard]] auto labelRects() const -> std::vector<QRectF>;
    // The parts under the pointer drawn highlighted: the nearest part, or every slice.
    void hoverPath(QPointF position);
    void setHoveredPart(std::optional<int> part);
    void drawPathEnds(QPainter& painter);
    // The selected part, if one is (not the main line).
    [[nodiscard]] auto selectedPart() const -> std::optional<int>;
    [[nodiscard]] auto impedanceAt(QPointF position) const -> std::optional<std::complex<double>>;
    void drawHovered(QPainter& painter);
    void drawTitleAndLegend(QPainter& painter);
    // The point under the pointer when hovering and there is one, else At: on every trace.
    [[nodiscard]] auto readoutEntries(bool hovering) const -> std::vector<ReadoutEntry>;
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
    // The chart's own area, and the readout's beside it.
    QRectF plotRect_;
    QRectF readoutRect_;
    int readoutRows_{};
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
    bool pathComplete_{true};
    std::vector<int> highlighted_;
    std::vector<int> hoverHighlighted_;
    std::optional<SmithPartReadout> partReadout_;
    QString pathLegend_;
    std::optional<int> hoveredPart_;
    std::function<void(std::optional<int>)> pathHovered_;
    QWidget* hint_{};
    std::function<void()> hintClosed_;
    // A handle pressed, and where, until the pointer moves far enough to drag it.
    std::optional<PressedHandle> pressedHandle_;
    // From the press to the handle's centre, kept while dragging.
    QPointF grip_;
    bool dragging_{};
    std::function<void(int, PathHandle, std::optional<std::complex<double>>, ChainEditStage)>
        pathDragged_;
    // A press off the handles and the points, which pans if it moves and selects the parts
    // under it if it does not.
    std::optional<QPointF> clickFrom_;
    std::function<void(std::optional<int>)> pathClicked_;
    bool hasSelection_{};
};

}
