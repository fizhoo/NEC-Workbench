#pragma once

#include "model/FeedChain.h"

#include <QColor>
#include <QIcon>
#include <QPalette>

class QComboBox;

namespace necwb::ui {

// The families a feed system's parts are coloured by, on the Smith chart, the network strip and
// the Feed page. Colour is never the only cue: each part also has its label (B1, L2, OS3), the
// series line is dashed, and the main line's slices carry no label.
enum class PartFamily { MainLine, Transformer, Inductor, Capacitor, Resistor, Stub, SeriesLine };

[[nodiscard]] auto partFamily(model::MatchKind kind) -> PartFamily;
// The family's colour for a background: a light set on a light Base, a lighter set on a dark
// one. Each keeps at least 4:1 contrast on its background and stays apart from the other
// families and the chart's trace colours (chartTraceColor) by a CIE76 ΔE of 25 or more.
[[nodiscard]] auto familyColor(PartFamily family, const QPalette& palette) -> QColor;
[[nodiscard]] auto familyColor(PartFamily family, bool darkBackground) -> QColor;
[[nodiscard]] auto isDarkBackground(const QPalette& palette) -> bool;
// The Smith chart's own colours, which the part colours were chosen against: the swept curve
// (its overlay dashed, its live points hollow, in the same colour), the measured file (dash-dot)
// and the constant-SWR circle (dashed).
enum class ChartTrace { Model, Measured, SwrCircle };
[[nodiscard]] auto chartTraceColor(ChartTrace trace, bool darkBackground) -> QColor;
// The "Show at" combo the Smith chart and the SWR plots share, in plain words: its items and
// their data (the ReferencePlane, as saved), and its tooltip.
void addShowAtItems(QComboBox* box);
[[nodiscard]] auto showAtToolTip() -> QString;

// Dashed for the series line, solid for the rest.
[[nodiscard]] auto familyPenStyle(PartFamily family) -> Qt::PenStyle;
// A small swatch in the family's colour: a filled square, two dashes for the series line.
[[nodiscard]] auto familySwatch(PartFamily family, const QPalette& palette, int size) -> QIcon;

}
