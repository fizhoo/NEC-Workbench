#include "ui/analysis/MeasuredMenu.h"

#include <QAction>
#include <QActionGroup>
#include <QLabel>
#include <QMenu>
#include <QVBoxLayout>

namespace necwb::ui {

MeasuredInfoPopup::MeasuredInfoPopup(QWidget* parent)
    : QFrame(parent, Qt::Tool)
{
    setObjectName(QStringLiteral("measuredInfo"));
    setWindowTitle(tr("Measured File"));
    setAttribute(Qt::WA_DeleteOnClose, false);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 8, 10, 8);
    text_ = new QLabel(this);
    text_->setObjectName(QStringLiteral("measuredInfoText"));
    text_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    text_->setWordWrap(true);
    layout->addWidget(text_);
}

void MeasuredInfoPopup::setLines(const QStringList& lines)
{
    if (lines == lines_) return;
    lines_ = lines;
    text_->setText(lines.join(QLatin1Char('\n')));
    setProperty("lines", lines);
    adjustSize();
}

MeasuredMenu::MeasuredMenu(const QString& prefix, QWidget* parent)
    : QToolButton(parent)
{
    const auto name = [&prefix](const char* rest) { return prefix + QLatin1String(rest); };
    setObjectName(name("Measured"));
    setText(tr("Measured"));
    setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu(this);
    menu->setToolTipsVisible(true);
    load_ = menu->addAction(tr("Load…"));
    load_->setObjectName(name("LoadMeasured"));
    load_->setToolTip(tr("Show a measured .s1p file (S11) from an analyzer over the model"));
    show_ = menu->addAction(tr("Show"));
    show_->setObjectName(name("ShowMeasured"));
    show_->setCheckable(true);
    show_->setToolTip(tr("Show the measured file on the Smith chart and the sweep plots"));
    menu->addSeparator();
    auto* atGroup = new QActionGroup(menu);
    atFeedpoint_ = menu->addAction(tr("Measured at the antenna (feedpoint)"));
    atFeedpoint_->setObjectName(name("MeasuredAtFeedpoint"));
    atRadio_ = menu->addAction(tr("Measured at the radio (through the feed line)"));
    atRadio_->setObjectName(name("MeasuredAtRadio"));
    for (auto* action : {atFeedpoint_, atRadio_}) {
        action->setCheckable(true);
        action->setToolTip(tr("Where the analyzer was connected. At the antenna: straight to the "
                              "feedpoint, so the file is the antenna alone. At the radio: at the "
                              "radio end, through the feed line and the rest of the feed system. "
                              "Workbench moves the file through the feed system when it is shown "
                              "at the other end."));
        atGroup->addAction(action);
    }
    menu->addSeparator();
    infoAction_ = menu->addAction(tr("Info…"));
    infoAction_->setObjectName(name("MeasuredInfo"));
    infoAction_->setToolTip(tr("What the file holds and how it is shown"));
    remove_ = menu->addAction(tr("Remove"));
    remove_->setObjectName(name("RemoveMeasured"));
    setMenu(menu);

    connect(load_, &QAction::triggered, this, [this] { if (actions_.load) actions_.load(); });
    connect(show_, &QAction::triggered, this,
        [this](bool checked) { if (actions_.setShown) actions_.setShown(checked); });
    connect(atGroup, &QActionGroup::triggered, this, [this](QAction* action) {
        if (actions_.setMeasuredAt)
            actions_.setMeasuredAt(action == atRadio_ ? analysis::ReferencePlane::Radio
                                                      : analysis::ReferencePlane::Feedpoint);
    });
    connect(infoAction_, &QAction::triggered, this, [this] { showInfo(); });
    connect(remove_, &QAction::triggered, this, [this] { if (actions_.remove) actions_.remove(); });
    setState({}, {});
}

void MeasuredMenu::setActions(MeasuredActions actions)
{
    actions_ = std::move(actions);
}

void MeasuredMenu::setState(const MeasuredState& measured, const analysis::FeedPlanes& planes)
{
    measured_ = measured;
    planes_ = planes;
    const auto has = measured.data != nullptr;
    show_->setEnabled(has);
    show_->setChecked(has && measured.shown);
    (planes.measuredAt == analysis::ReferencePlane::Radio ? atRadio_ : atFeedpoint_)
        ->setChecked(true);
    // Where it was measured matters only with a feed system to move it through.
    for (auto* action : {atFeedpoint_, atRadio_}) action->setEnabled(planes.hasChain() && has);
    infoAction_->setEnabled(has);
    remove_->setEnabled(has);
    remove_->setText(has ? tr("Remove %1").arg(measured.data->name) : tr("Remove"));
    setToolTip(!has ? tr("Show a measured .s1p file (S11) from an analyzer over the model")
                    : measured.shown ? tr("Showing %1").arg(measured.data->name)
                                     : tr("%1 is hidden").arg(measured.data->name));
    if (info_) {
        if (has) info_->setLines(measuredInfoLines(measured_, planes_));
        else info_->close();
    }
}

void MeasuredMenu::showInfo()
{
    if (!measured_.data) return;
    if (!info_) info_ = new MeasuredInfoPopup(this);
    info_->setLines(measuredInfoLines(measured_, planes_));
    if (!info_->isVisible()) {
        info_->move(mapToGlobal(QPoint(0, height())));
        info_->show();
    }
    info_->raise();
}

void MeasuredMenu::hideEvent(QHideEvent* event)
{
    if (info_) info_->close();
    QToolButton::hideEvent(event);
}

}
