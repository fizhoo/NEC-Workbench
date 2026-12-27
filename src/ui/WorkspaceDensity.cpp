#include "ui/WorkspaceDensity.h"

#include <QApplication>
#include <QDialog>
#include <QSettings>
#include <QWidget>

#include <algorithm>

namespace necwb::ui {
namespace {

const auto DensityKey = QStringLiteral("appearance/workspaceDensity");
constexpr auto FollowsProperty = "followsWorkspaceDensity";
constexpr auto FontDeltaProperty = "workspaceDensityFontDelta";

}

auto workspaceDensityFromId(const QString& id) -> WorkspaceDensity
{
    if (id == QStringLiteral("spacious")) return WorkspaceDensity::Spacious;
    if (id == QStringLiteral("standard")) return WorkspaceDensity::Standard;
    return WorkspaceDensity::Compact;
}

auto workspaceDensityId(WorkspaceDensity density) -> QString
{
    switch (density) {
    case WorkspaceDensity::Compact: return QStringLiteral("compact");
    case WorkspaceDensity::Standard: return QStringLiteral("standard");
    case WorkspaceDensity::Spacious: return QStringLiteral("spacious");
    }
    return QStringLiteral("compact");
}

auto workspaceDensityScale(WorkspaceDensity density) -> qreal
{
    switch (density) {
    case WorkspaceDensity::Compact: return 1.0 / 3.0;
    case WorkspaceDensity::Standard: return 0.5;
    case WorkspaceDensity::Spacious: return 5.0 / 6.0;
    }
    return 1.0 / 3.0;
}

auto workspaceDensityFontSize(WorkspaceDensity density) -> int
{
    switch (density) {
    case WorkspaceDensity::Compact: return 9;
    case WorkspaceDensity::Standard: return 10;
    case WorkspaceDensity::Spacious: return 11;
    }
    return 9;
}

auto workspaceStyleSheet(WorkspaceDensity density) -> QString
{
    const auto controlHeight = density == WorkspaceDensity::Compact ? 20
        : density == WorkspaceDensity::Standard ? 24 : 28;
    const auto horizontalPadding = density == WorkspaceDensity::Compact ? 4
        : density == WorkspaceDensity::Standard ? 6 : 8;
    const auto tabPadding = density == WorkspaceDensity::Compact ? 3
        : density == WorkspaceDensity::Standard ? 5 : 7;
    const auto toolbarHeight = density == WorkspaceDensity::Compact ? 24
        : density == WorkspaceDensity::Standard ? 29 : 34;
    // A spin box gets a height only, never a padding, border or margin: any of those makes the
    // style sheet lay out its edit field itself, leaving room for one arrow button on the right.
    // The Windows 11 style puts Up and Down side by side, so the edit field then covered the Up
    // arrow and took its clicks. With a height alone, the native style places every part.
    return QStringLiteral(
        "QToolBar { spacing: 2px; padding: 0px 2px; min-height: %1px; }"
        "QToolButton { padding: 1px %2px; }"
        "QPushButton, QComboBox, QLineEdit { min-height: %3px; padding: 1px %2px; }"
        "QAbstractSpinBox { min-height: %3px; }"
        "QPushButton[pendingChanges=\"true\"] { background-color: #d98218; color: white; font-weight: 600; }"
        "QTabBar::tab { padding: %4px %5px; }"
        "QHeaderView::section { padding: 2px %2px; }"
        "QTableView::item, QTreeView::item, QListView::item { padding: 1px %2px; }"
        "QStatusBar { min-height: %3px; }"
    ).arg(toolbarHeight).arg(horizontalPadding).arg(controlHeight).arg(tabPadding).arg(tabPadding + 4);
}

auto savedWorkspaceDensity() -> WorkspaceDensity
{
    return workspaceDensityFromId(QSettings{}.value(DensityKey, QStringLiteral("compact")).toString());
}

void saveWorkspaceDensity(WorkspaceDensity density)
{
    QSettings{}.setValue(DensityKey, workspaceDensityId(density));
}

void applyWorkspaceDensityFont(QWidget* root, WorkspaceDensity density)
{
    const auto baseFontSize = workspaceDensityFontSize(density);
    const auto initialBaseFontSize = QApplication::font().pointSize();
    const auto updateFont = [baseFontSize, initialBaseFontSize](QWidget* widget) {
        if (!widget->property(FontDeltaProperty).isValid()) {
            const auto pointSize = widget->font().pointSize();
            if (pointSize > 0) widget->setProperty(FontDeltaProperty, pointSize - initialBaseFontSize);
        }
        auto font = widget->font();
        font.setPointSize(std::max(6, baseFontSize + widget->property(FontDeltaProperty).toInt()));
        widget->setFont(font);
    };
    updateFont(root);
    for (auto* widget : root->findChildren<QWidget*>()) updateFont(widget);
}

void followWorkspaceDensity(QWidget* window)
{
    window->setProperty(FollowsProperty, true);
}

auto followsWorkspaceDensity(const QWidget* window) -> bool
{
    return window != nullptr && window->isWindow()
        && (qobject_cast<const QDialog*>(window) != nullptr || window->property(FollowsProperty).toBool());
}

}
