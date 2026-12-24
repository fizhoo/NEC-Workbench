#include "ui/analysis/FeedPartStyle.h"

#include <QPainter>
#include <QPixmap>

#include <algorithm>

namespace necwb::ui {

auto partFamily(model::MatchKind kind) -> PartFamily
{
    using model::MatchKind;
    switch (kind) {
    case MatchKind::SeriesInductor:
    case MatchKind::ShuntInductor: return PartFamily::Inductor;
    case MatchKind::SeriesCapacitor:
    case MatchKind::ShuntCapacitor: return PartFamily::Capacitor;
    case MatchKind::SeriesResistor:
    case MatchKind::ShuntResistor: return PartFamily::Resistor;
    case MatchKind::Transformer:
    case MatchKind::Balun: return PartFamily::Transformer;
    case MatchKind::SeriesLine: return PartFamily::SeriesLine;
    case MatchKind::OpenStub:
    case MatchKind::ShortStub: return PartFamily::Stub;
    }
    return PartFamily::MainLine;
}

auto isDarkBackground(const QPalette& palette) -> bool
{
    return palette.color(QPalette::Base).lightnessF() < 0.5;
}

auto familyColor(PartFamily family, bool darkBackground) -> QColor
{
    // Chosen against the trace colours (design §9): the proposed purple #6B3FA0 sat on the
    // trace purple, so the balun and transformer are plum; the inductor is olive and the
    // capacitor ochre, away from the trace green and orange.
    switch (family) {
    case PartFamily::MainLine:
    case PartFamily::SeriesLine: return darkBackground ? QColor(0x9D, 0xB2, 0xBF) : QColor(0x5F, 0x7A, 0x8A);
    case PartFamily::Transformer: return darkBackground ? QColor(0xC7, 0x9A, 0xC9) : QColor(0x7A, 0x3A, 0x7A);
    case PartFamily::Inductor: return darkBackground ? QColor(0xA6, 0xC4, 0x6A) : QColor(0x5E, 0x7F, 0x12);
    case PartFamily::Capacitor: return darkBackground ? QColor(0xE0, 0xB5, 0x4F) : QColor(0x96, 0x68, 0x00);
    case PartFamily::Resistor: return darkBackground ? QColor(0xC4, 0x9A, 0x7C) : QColor(0x8A, 0x5A, 0x3C);
    case PartFamily::Stub: return darkBackground ? QColor(0x5C, 0xC8, 0xC0) : QColor(0x00, 0x7A, 0x80);
    }
    return {};
}

auto familyColor(PartFamily family, const QPalette& palette) -> QColor
{
    return familyColor(family, isDarkBackground(palette));
}

auto familyPenStyle(PartFamily family) -> Qt::PenStyle
{
    return family == PartFamily::SeriesLine ? Qt::DashLine : Qt::SolidLine;
}

auto familySwatch(PartFamily family, const QPalette& palette, int size) -> QIcon
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto color = familyColor(family, palette);
    if (family == PartFamily::SeriesLine) {
        // Dashed, as it is drawn on the chart.
        painter.setPen(QPen(color, size / 4.0, Qt::SolidLine, Qt::FlatCap));
        const auto y = size / 2.0;
        painter.drawLine(QPointF(0.5, y), QPointF(size * 0.4, y));
        painter.drawLine(QPointF(size * 0.6, y), QPointF(size - 0.5, y));
    } else {
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        const auto inset = size * 0.12;
        painter.drawRoundedRect(QRectF(inset, inset, size - 2 * inset, size - 2 * inset), 2, 2);
    }
    painter.end();
    return QIcon(pixmap);
}

auto networkStripIcon(const QPalette& palette, int height) -> QIcon
{
    const auto side = std::max(4, height * 5 / 8);
    const auto gap = std::max(2, side / 2);
    const auto width = 3 * side + 2 * gap;
    QPixmap pixmap(width, height);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto y = (height - side) / 2.0;
    painter.setPen(QPen(familyColor(PartFamily::MainLine, palette), 1.5));
    painter.drawLine(QPointF(0, height / 2.0), QPointF(width, height / 2.0));
    painter.setPen(Qt::NoPen);
    auto x = 0.0;
    for (const auto family : {PartFamily::Transformer, PartFamily::Stub, PartFamily::Capacitor}) {
        painter.setBrush(familyColor(family, palette));
        painter.drawRoundedRect(QRectF(x, y, side, side), 1.5, 1.5);
        x += side + gap;
    }
    painter.end();
    return QIcon(pixmap);
}

}
