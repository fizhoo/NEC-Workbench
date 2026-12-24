#include "ui/WheelGuard.h"

#include <QAbstractSpinBox>
#include <QComboBox>
#include <QEvent>
#include <QObject>
#include <QWidget>

namespace necwb::ui {
namespace {

class WheelFilter final : public QObject {
public:
    using QObject::QObject;

protected:
    auto eventFilter(QObject* watched, QEvent* event) -> bool override
    {
        if (event->type() != QEvent::Wheel) return false;
        const auto* widget = qobject_cast<QWidget*>(watched);
        if (widget == nullptr || widget->hasFocus()) return false;
        // Not taken here: ignored, so the application passes it on to the parent.
        event->ignore();
        return true;
    }
};

}

void guardWheel(QWidget* root)
{
    if (root == nullptr) return;
    // One filter per root, found again by name on a later call.
    const auto name = QStringLiteral("necwbWheelGuard");
    auto* filter = root->findChild<QObject*>(name, Qt::FindDirectChildrenOnly);
    if (filter == nullptr) {
        filter = new WheelFilter(root);
        filter->setObjectName(name);
    }
    const auto guard = [filter](QWidget* box) {
        box->setFocusPolicy(Qt::StrongFocus);
        box->removeEventFilter(filter);
        box->installEventFilter(filter);
    };
    for (auto* box : root->findChildren<QAbstractSpinBox*>()) guard(box);
    for (auto* box : root->findChildren<QComboBox*>()) guard(box);
}

}
