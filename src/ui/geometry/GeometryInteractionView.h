#pragma once

#include "analysis/SegmentCurrentDisplay.h"
#include "model/AntennaModel.h"
#include "model/ModelSetup.h"
#include "model/SegmentSharing.h"
#include "ui/geometry/InfoLine.h"

#include <QWidget>

#include <functional>
#include <memory>
#include <optional>
#include <utility>

class QContextMenuEvent;
class QMouseEvent;
class QResizeEvent;
class QPainter;
class QPen;

namespace necwb::ui {

enum class GeometryContextAction {
    None,
    Properties,
    Delete,
    AddExcitation,
    AddLoad,
    TransmissionLineEndpoint,
    CancelTransmissionLine,
    SplitWire,
    FitView,
};

struct GeometryWireMenuOptions {
    bool editable{};
    bool transmissionLinePending{};
    bool splitAvailable{};
    bool allowSplit{};
    bool allowDelete{};
    bool allowFit{};
};

// "2 wires", or "2 wires · 6 patches" when the model has patches, for a view's info line.
[[nodiscard]] auto geometryCounts(const model::AntennaModel& model) -> QString;

class GeometryInteractionView : public QWidget {
    Q_OBJECT

public:
    // How far a selection's light ring and then its rim reach beyond the selected stroke, in
    // pixels (drawSelectionHalo).
    static constexpr double SelectionRing = 2.5;
    static constexpr double SelectionRim = 2.0;

    using QWidget::QWidget;

    // Shows a model just opened: fits the view and clears the selection.
    virtual void setModel(const model::AntennaModel& model) = 0;
    // Shows an edited model, keeping the zoom and the selection.
    virtual void updateModel(const model::AntennaModel& model) = 0;
    virtual void fitToView() = 0;
    void selectWire(int tag);
    void setExcitations(const std::vector<model::Excitation>& excitations);
    void setAttachments(const std::vector<model::LoadDefinition>& loads,
        const std::vector<model::TransmissionLineDefinition>& transmissionLines,
        const std::vector<model::NetworkDefinition>& networks = {});
    // Segments with more than one source, load, line end, or network port; hovering one
    // explains how NEC connects them.
    void setSharedSegments(const std::vector<model::SharedSegment>& sharedSegments);
    void setPendingTransmissionLineEndpoint(std::optional<std::pair<int, int>> endpoint);
    void selectExcitation(std::size_t sourceLine);
    void selectLoad(std::size_t sourceLine);
    void selectTransmissionLine(std::size_t sourceLine);
    void selectNetwork(std::size_t sourceLine);
    [[nodiscard]] auto model() const -> const model::AntennaModel& { return model_; }
    // Colours each segment by its current, or draws the wires plain when currents is null.
    // The note ("currents out of date") goes in the info line either way.
    void setCurrents(std::shared_ptr<const analysis::DisplayedCurrents> currents, QString note);
    [[nodiscard]] auto showsCurrents() const -> bool { return currents_ != nullptr; }
    // What the line under the view shows: notes first, then the counts, settings and cursor
    // in the order they are dropped from a narrow line (InfoPart).
    [[nodiscard]] virtual auto infoParts() const -> std::vector<InfoPart> = 0;
    // The whole line, as its tooltip shows it.
    [[nodiscard]] auto infoText() const -> QString { return joinInfoParts(infoParts()); }

signals:
    void infoChanged();
    void wireSelected(int tag);
    void wirePropertiesRequested(int tag);
    void excitationSelected(std::size_t sourceLine);
    void addExcitationRequested(int wireTag, int segment);
    void editExcitationRequested(std::size_t sourceLine);
    void deleteExcitationRequested(std::size_t sourceLine);
    void loadSelected(std::size_t sourceLine);
    void transmissionLineSelected(std::size_t sourceLine);
    void addLoadRequested(int wireTag, int segment);
    void transmissionLineEndpointRequested(int wireTag, int segment);
    void cancelTransmissionLineRequested();
    void editLoadRequested(std::size_t sourceLine);
    void editTransmissionLineRequested(std::size_t sourceLine);
    void deleteLoadRequested(std::size_t sourceLine);
    void deleteTransmissionLineRequested(std::size_t sourceLine);
    void networkSelected(std::size_t sourceLine);
    void editNetworkRequested(std::size_t sourceLine);
    void deleteNetworkRequested(std::size_t sourceLine);

protected:
    auto event(QEvent* event) -> bool override;
    void contextMenuEvent(QContextMenuEvent* event) final;
    void mouseDoubleClickEvent(QMouseEvent* event) final;
    void resizeEvent(QResizeEvent* event) override;
    virtual auto wireAt(const QPointF& position) const -> std::optional<int> = 0;
    virtual auto excitationAt(const QPointF& position) const -> std::optional<std::size_t> = 0;
    virtual auto loadAt(const QPointF& position) const -> std::optional<std::size_t> = 0;
    virtual auto transmissionLineAt(const QPointF& position) const
        -> std::optional<std::size_t> = 0;
    virtual auto networkAt(const QPointF& position) const -> std::optional<std::size_t> = 0;
    virtual auto segmentAt(int wireTag, const QPointF& position) const -> int = 0;
    virtual auto wireMenuOptions(int tag, const QPointF& position) const
        -> GeometryWireMenuOptions = 0;
    virtual void handleWireContextAction(
        GeometryContextAction action, int tag, const QPointF& position) = 0;
    virtual void showEmptyContextMenu(QContextMenuEvent* event) = 0;

    void clearSelection();
    // Draws the TL and NT connectors and a pending TL start, `toScreen` placing a model point.
    void drawConnectors(QPainter& painter,
        const std::function<QPointF(const model::Point3D&)>& toScreen) const;
    void setInteractionModel(const model::AntennaModel& model, bool resetWireSelection);
    // A selection outline that does not rely on hue, since the current colours include the
    // selection orange, and hides none of them: `draw` draws the outline of what is selected
    // twice, first as a thin rim in the text colour, then as a light ring inside it, each wider
    // than `strokeWidth`; the caller then draws the selected thing itself, current colours and
    // all, at full width on the ring. Even the darkest current colour shows against the ring,
    // and the rim shows the ring on a light background.
    void drawSelectionHalo(QPainter& painter, double strokeWidth, const std::function<void()>& draw) const;
    [[nodiscard]] auto currentsNote() const -> const QString& { return currentsNote_; }

    model::AntennaModel model_;
    std::vector<model::Excitation> excitations_;
    std::vector<model::LoadDefinition> loads_;
    std::vector<model::TransmissionLineDefinition> transmissionLines_;
    std::vector<model::NetworkDefinition> networks_;
    std::vector<model::SharedSegment> sharedSegments_;
    std::optional<int> selectedWireTag_;
    std::optional<std::size_t> selectedExcitationLine_;
    std::optional<std::size_t> selectedLoadLine_;
    std::optional<std::size_t> selectedTransmissionLine_;
    std::optional<std::size_t> selectedNetworkLine_;
    std::optional<std::pair<int, int>> pendingTransmissionLineEndpoint_;
    // A fitted view fits again whenever it is resized, as the window and splitters settle,
    // until the user zooms, pans or orbits it.
    bool keepFitted_{true};
    std::shared_ptr<const analysis::DisplayedCurrents> currents_;

private:
    QString currentsNote_;
};

}
