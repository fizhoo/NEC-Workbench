#pragma once

#include <QLabel>
#include <QString>
#include <QStringList>

#include <vector>

class QFontMetrics;

namespace necwb::ui {

// One piece of a geometry view's info line. Notes ("seen end-on", "Currents out of date: run
// again") are never dropped; the rest are dropped when the line is too narrow, the highest
// dropOrder first: the cursor, then snap, then grid, then the counts.
struct InfoPart {
    enum Drop { Never = 0, Counts = 1, Grid = 2, Snap = 3, Cursor = 4 };
    QString text;
    int dropOrder{Never};
};

// The whole line, every part in order, for the tooltip.
[[nodiscard]] auto joinInfoParts(const std::vector<InfoPart>& parts) -> QString;
// What fits `width`, one string per line: one line, with parts dropped as InfoPart says; and
// when the notes alone do not fit on it, a line per note instead, so no note is cut unless it
// is wider than `width` by itself.
[[nodiscard]] auto fitInfoParts(const std::vector<InfoPart>& parts, const QFontMetrics& metrics, int width)
    -> QStringList;

// The label for a view's info line: shows what fits of its parts (fitInfoParts), on a line
// per note when the notes need it, and holds the whole line as its text and tooltip, so it
// never sets the width of its pane.
class InfoLine final : public QLabel {
public:
    using QLabel::QLabel;

    void setParts(std::vector<InfoPart> parts);
    // The lines as they are drawn at the label's width.
    [[nodiscard]] auto shownText() const -> QString;
    [[nodiscard]] auto minimumSizeHint() const -> QSize override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    // As tall as the lines that fit its width.
    void fitHeight();

    std::vector<InfoPart> parts_;
};

}
