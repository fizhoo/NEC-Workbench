#pragma once

class QWidget;

namespace necwb::ui {

// The mouse wheel over a spin box or combo box under root changes it only while it has the
// keyboard focus; otherwise the wheel goes on to what holds it, such as a scrolling pane, so
// scrolling a page never edits the field that passes under the pointer. Each box takes the focus
// on a click or Tab (Qt::StrongFocus), not from the wheel. Boxes added to root later are not
// covered: call it again.
void guardWheel(QWidget* root);

}
