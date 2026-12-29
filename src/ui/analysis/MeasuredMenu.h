#pragma once

#include "analysis/FeedChain.h"
#include "ui/analysis/MeasuredData.h"

#include <QFrame>
#include <QPointer>
#include <QToolButton>

#include <functional>

class QAction;
class QLabel;

namespace necwb::ui {

// What Measured ▾ asks of the one shared measurement (ResultsController owns it).
struct MeasuredActions {
    std::function<void()> load{};
    std::function<void(bool shown)> setShown{};
    std::function<void(analysis::ReferencePlane measuredAt)> setMeasuredAt{};
    std::function<void()> remove{};
};

// Measured ▾ → Info…: a small window of its own, not modal, saying what the file is and how it
// is shown. It follows the measurement while open.
class MeasuredInfoPopup final : public QFrame {
public:
    explicit MeasuredInfoPopup(QWidget* parent);
    void setLines(const QStringList& lines);
    [[nodiscard]] auto lines() const -> QStringList { return lines_; }

private:
    QLabel* text_{};
    QStringList lines_;
};

// Measured ▾, the same on the Smith chart and the sweep plots: Load…, Show, where it was
// measured, Info… and Remove. Its object names start with a prefix ("smith", "sweep"):
// smithMeasured, smithLoadMeasured, smithShowMeasured, smithMeasuredAtFeedpoint,
// smithMeasuredAtRadio, smithMeasuredInfo, smithRemoveMeasured.
class MeasuredMenu final : public QToolButton {
public:
    MeasuredMenu(const QString& prefix, QWidget* parent);
    void setActions(MeasuredActions actions);
    void setState(const MeasuredState& measured, const analysis::FeedPlanes& planes);
    // Opens Info… (or raises it), as the menu does.
    void showInfo();
    [[nodiscard]] auto infoPopup() const -> MeasuredInfoPopup* { return info_; }

private:
    MeasuredActions actions_;
    MeasuredState measured_;
    analysis::FeedPlanes planes_;
    QAction* load_{};
    QAction* show_{};
    QAction* atFeedpoint_{};
    QAction* atRadio_{};
    QAction* infoAction_{};
    QAction* remove_{};
    QPointer<MeasuredInfoPopup> info_;

protected:
    // Info… belongs to the view it was opened from: only the view on screen is kept up to date,
    // so the pop-up closes when its view leaves the screen.
    void hideEvent(QHideEvent* event) override;
};

}
