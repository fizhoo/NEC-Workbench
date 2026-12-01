#include "ui/geometry/InfoLine.h"

#include <QFontMetrics>
#include <QPainter>

#include <algorithm>

namespace necwb::ui {
namespace {

auto join(const std::vector<InfoPart>& parts) -> QString
{
    QStringList texts;
    for (const auto& part : parts)
        if (!part.text.isEmpty()) texts << part.text;
    return texts.join(QStringLiteral(" · "));
}

}

auto joinInfoParts(const std::vector<InfoPart>& parts) -> QString
{
    return join(parts);
}

auto fitInfoParts(const std::vector<InfoPart>& parts, const QFontMetrics& metrics, int width) -> QStringList
{
    auto kept = parts;
    while (metrics.horizontalAdvance(join(kept)) > width) {
        const auto next = std::ranges::max_element(kept, {}, &InfoPart::dropOrder);
        if (next == kept.end() || next->dropOrder == InfoPart::Never) {
            // Only notes are left and they do not fit together: a line each.
            QStringList lines;
            for (const auto& note : kept)
                if (!note.text.isEmpty()) lines << metrics.elidedText(note.text, Qt::ElideRight, width);
            return lines;
        }
        kept.erase(next);
    }
    const auto line = join(kept);
    return line.isEmpty() ? QStringList{} : QStringList{line};
}

void InfoLine::setParts(std::vector<InfoPart> parts)
{
    parts_ = std::move(parts);
    const auto whole = join(parts_);
    setText(whole);
    setToolTip(whole);
    fitHeight();
    update();
}

auto InfoLine::shownText() const -> QString
{
    return fitInfoParts(parts_, fontMetrics(), contentsRect().width()).join(QLatin1Char('\n'));
}

auto InfoLine::minimumSizeHint() const -> QSize
{
    return {0, QLabel::minimumSizeHint().height()};
}

void InfoLine::fitHeight()
{
    const auto lines = std::max<qsizetype>(1, fitInfoParts(parts_, fontMetrics(), contentsRect().width()).size());
    const auto margins = contentsMargins();
    const auto height = static_cast<int>(lines) * fontMetrics().lineSpacing() + margins.top() + margins.bottom();
    if (height != this->height() || minimumHeight() != height) setFixedHeight(height);
}

void InfoLine::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setPen(palette().color(foregroundRole()));
    painter.drawText(contentsRect(), (alignment() & Qt::AlignHorizontal_Mask) | Qt::AlignVCenter, shownText());
}

void InfoLine::resizeEvent(QResizeEvent* event)
{
    QLabel::resizeEvent(event);
    fitHeight();
}

}
