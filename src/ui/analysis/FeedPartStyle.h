#pragma once

#include "model/FeedChain.h"

#include <QColor>
#include <QIcon>
#include <QPalette>

namespace necwb::ui {

// The families a feed system's parts are coloured by, on the Smith chart, the network strip and
// the Feed page. Colour is never the only cue: each part also has its label (B1, L2, OS3), the
// series line is dashed, and the main line's slices carry no label.
enum class PartFamily { MainLine, Transformer, Inductor, Capacitor, Resistor, Stub, SeriesLine };

[[nodiscard]] auto partFamily(model::MatchKind kind) -> PartFamily;
// The family's colour for a background: a light set on a light Base, a lighter set on a dark
// one. Each keeps at least 3:1 contrast on its background and stays apart from the chart's
// trace colours (the theme highlight, red, green, purple, orange and the measured magenta).
[[nodiscard]] auto familyColor(PartFamily family, const QPalette& palette) -> QColor;
[[nodiscard]] auto familyColor(PartFamily family, bool darkBackground) -> QColor;
[[nodiscard]] auto isDarkBackground(const QPalette& palette) -> bool;
// Dashed for the series line, solid for the rest.
[[nodiscard]] auto familyPenStyle(PartFamily family) -> Qt::PenStyle;
// A small swatch in the family's colour: a filled square, two dashes for the series line.
[[nodiscard]] auto familySwatch(PartFamily family, const QPalette& palette, int size) -> QIcon;
// The network strip's own icon: three swatches in a row, joined by the main line's colour.
[[nodiscard]] auto networkStripIcon(const QPalette& palette, int height) -> QIcon;

}
