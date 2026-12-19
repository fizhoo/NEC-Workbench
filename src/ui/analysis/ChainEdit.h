#pragma once

namespace necwb::ui {

// Where an edit of the feed chain made on the Smith chart stands. A drag sends Moving at each
// step once it has gone past the drag distance, then Done when released or Cancelled on Escape;
// a click that never moves sends nothing.
enum class ChainEditStage { Moving, Done, Cancelled };

}
