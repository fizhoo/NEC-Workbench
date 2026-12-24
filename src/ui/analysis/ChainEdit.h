#pragma once

namespace necwb::ui {

// Where an edit of the feed chain made on the Smith chart stands. A drag sends Moving at each
// step once it has gone past the drag distance, then Done when released or Cancelled on Escape;
// a click that never moves sends nothing.
enum class ChainEditStage { Moving, Done, Cancelled };

// Which of the selected part's handles is dragged: its value (a circle at its radio-side end)
// or, for a part along the main line, its position (a square at its antenna-side end).
enum class PathHandle { Value, Position };

}
