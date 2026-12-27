#include "ui/analysis/FeedPartStyle.h"

#include "analysis/FeedChain.h"

#include <QComboBox>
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
    // Bold, clearly different hues from the Okabe-Ito colour-blind-safe set (design §9): the
    // originals, a little lighter, on a dark background; darker shades of the same hues on a
    // light one, for 4:1 contrast. The main line is a neutral grey, its slices unlabelled.
    switch (family) {
    case PartFamily::MainLine:
    case PartFamily::SeriesLine: return darkBackground ? QColor(0xA3, 0xA3, 0xA3) : QColor(0x73, 0x73, 0x73);
    // Reddish purple.
    case PartFamily::Transformer: return darkBackground ? QColor(0xE0, 0x8F, 0xBE) : QColor(0xA8, 0x48, 0x7F);
    // Bluish green.
    case PartFamily::Inductor: return darkBackground ? QColor(0x19, 0xC4, 0x96) : QColor(0x00, 0x7A, 0x5A);
    // Orange.
    case PartFamily::Capacitor: return darkBackground ? QColor(0xE6, 0x9F, 0x00) : QColor(0xB4, 0x6B, 0x00);
    // Vermillion, darker than the orange on a light background so the two stay apart for
    // red-green colour blindness too.
    case PartFamily::Resistor: return darkBackground ? QColor(0xFF, 0x7F, 0x4D) : QColor(0x8C, 0x2D, 0x00);
    // Blue.
    case PartFamily::Stub: return darkBackground ? QColor(0x4F, 0xB0, 0xF0) : QColor(0x00, 0x68, 0xA8);
    }
    return {};
}

auto chartTraceColor(ChartTrace trace, bool darkBackground) -> QColor
{
    switch (trace) {
    // Neutral, so no part's hue is taken and the theme's accent (any colour on Windows) cannot
    // fall on one.
    case ChartTrace::Model: return darkBackground ? QColor(0xF2, 0xF2, 0xF2) : QColor(0x1E, 0x1E, 0x1E);
    // The Okabe-Ito yellow, dash-dot; a dark gold on a light background.
    case ChartTrace::Measured: return darkBackground ? QColor(0xF0, 0xE4, 0x42) : QColor(0x6E, 0x62, 0x00);
    // A quiet guide, lighter (or darker) than the main line, so the two stay apart.
    case ChartTrace::SwrCircle: return darkBackground ? QColor(0x66, 0x66, 0x66) : QColor(0xB4, 0xB4, 0xB4);
    }
    return {};
}

auto familyColor(PartFamily family, const QPalette& palette) -> QColor
{
    return familyColor(family, isDarkBackground(palette));
}

void addShowAtItems(QComboBox* box)
{
    box->addItem(QObject::tr("Show at: Antenna"), static_cast<int>(analysis::ReferencePlane::Feedpoint));
    box->addItem(QObject::tr("Show at: Radio"), static_cast<int>(analysis::ReferencePlane::Radio));
    box->setToolTip(showAtToolTip());
}

auto showAtToolTip() -> QString
{
    return QObject::tr("Antenna: the antenna's own impedance at its feedpoint. Radio: what the "
                       "radio sees after the feed system (balun, feed line and matching parts).");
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

}
