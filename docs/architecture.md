# Architecture

NEC Workbench separates authored NEC source, semantic model data, solver
integration, analysis results, and Qt presentation. The central rule is that the
authored NEC document remains authoritative.

## Components

- `model` — solver-independent antenna objects and geometry utilities in SI units
- `nec` — parsing, source preservation, card metadata, validation, symbols, and conversion
- `analysis` — solver input, process protocols, output parsing, validation studies,
  frequency plans, objectives, and optimization searches
- `ui` — Qt Widgets workspaces and renderers

`necwb_core` excludes Qt. The GUI invokes core services rather than duplicating
NEC or optimization behavior in widgets.

## Source and Semantic Model

`NecDocument` preserves source lines, comments, whitespace, line endings, and
unknown extensions. Raw Source and the card tables are two views of this same
document. Structured edits replace only mapped lines and enter the shared
Undo/Redo history. Line endings are kept in memory only: File › Save writes the editor's
text in text mode, so a saved file takes the platform's newline convention rather than the
one it was opened with (a CRLF deck saved on Linux comes back with LF).

`AntennaModel` is a checked semantic view used for geometry, attachment markers,
validation, and rendering. It does not replace the source deck. Unsupported
semantics remain preserved in source even when Workbench cannot display them.

Semantic geometry uses meters internally. Display units and grid units are UI
choices. Authored deck scaling, including ordered `GS` operations, remains part
of the model's NEC meaning.

Supported semantic geometry includes ordinary and tapered wires, arcs, helices,
ordered `GM`/`GX`/`GR` transformations, and surface patches. Generated paths and
patches remain read-only graphically so Workbench does not flatten or rewrite the
cards that produced them.

## Editing and History

The main window owns one authoritative `QTextDocument` and one chronological edit
history. Raw typing, structured-card changes, geometry operations, setup changes,
parameter application, and analysis-request edits all pass through the same
source transaction and refresh path.

Human-readable operation metadata supplements Qt's text undo stack (`SourceHistory`,
which also routes `Ctrl+Z` and `Ctrl+Y` to it from any field outside Raw Source). Undo
and Redo may navigate back to the workspace that originated an edit, but never maintain
a second model state.

Symbolic geometry is protected from operations that would replace expressions
with resolved numbers. Field parameterization occurs through the card tables;
Model Parameters edits the resulting `SY` definitions. Optimize consumes those
same definitions.

## Workspaces

The main window is resizable and laid out by `WorkbenchLayout`: one splitter with three
panes. With no model the center shows `StartPanel` (`ui/start`: New, Open, Open Example and
the recent models, kept with their open dates by `recentModels`); at launch `main` asks
`MainWindow::reopenLastModel` to reopen the newest one, guarded by a settings flag that is
set while it opens, so a model that crashed the last launch is skipped. Open Example (the
File menu's action, which the start panel's button triggers) goes through `exampleModels`
(`ui/start/ExampleModels`): `openFileAtPath` opens any file inside the shipped examples folder
as an untitled, unchanged copy titled "(example)", which never enters the recent models;
Save on it is Save As, starting in Documents/NEC Workbench; `writeFile` never writes into the
examples folder; and closing on such a copy makes the next launch reopen nothing. `WorkbenchToolBar` runs
across the top. The left column (`ui/modeltree`) is a `ModelColumn`: the `ModelTree`
(the frequency, ground, requests and Z0 rows with their values, groups with counts, a row
per wire, source, load, line, and network, right-click Add
on the card groups, and the model-quality studies), the `VariablesSection` (a slider row per `SY` variable, each
committed change one `SY` edit; while dragging, `GeometryPreview` redraws the wires from
the resolved symbols at most once a frame, without touching the deck), and the
`PropertiesPane`, which hosts one page for the selection: a group's table from
`CardTables` (the wire table and filtered `StructuredCardEditor`s), which is also the only
editor of each wire, source, load, line, and network (an item selects its row, an arc or
helix its `GA`/`GH` row in Other; a cell edit rewrites only its own field; the line under
the table explains the selected row, and a row's type relabels the headers), the setup
pages, and the Parameters table. The pane holds only
the page on screen, and offers ⇔ whenever that page is wider than the column (every column
of its table, if it has one); ⇔ asks `WorkbenchLayout` to widen the column to the page and
puts it back for a page that fits. The pane applies valid pending edits when the selection
changes and asks only about invalid ones. New EX, LD, TL and NT cards are placed by
`nec::setupCardInsertionIndex`. Every card table hands its number cells to one
`SymbolCells` (`ui/cards`): it shows an expression cell's resolved value and edits it as
written, offers the symbols for the word being typed, owns the Make Variable… / Replace
menu, and sends a typed name or expression to `enterFieldExpression`
(`ui/cards/SymbolPrompt`), which asks under the cell for the value of each new name, adds
its `SY` card with `nec::insertSymbolDefinition`, and writes only that field. The center
shows the geometry editor (`GeometryWorkspace`: a compact toolbar for snapping, units and
settings over either the 2D views in `GeometryPlanes`, which puts `geometry::widestPlane` in
the big view when a model opens and swaps on request, or the 3D view; the big view's title
line holds the Top, Front, Side, 3D, Fit and Currents buttons, which the View menu shares
and which bring the geometry forward from the Deck or a result view, keeping its 2D or 3D
page; Units builds its control per place, so a narrow toolbar's ›› menu gets a working copy;
and each view's notes, counts, grid, snap and cursor go in a thin info line under it
(`InfoLine`), never over the drawing: notes such as "seen end-on" first, and on a narrow line
the cursor, snap, grid and counts dropped in that order before a note is cut, the notes then
taking a line each, with the whole line in the tooltip; the wire, source and load labels go through `LabelPlacer`, which places them after
everything else is drawn, beside their anchor on the side facing the middle of the view,
whole inside it and clear of the markers, the wire-end dots and the labels placed before). In its place the center shows one
of the other views, each a `CenterView` under the same `CenterViewHeader` (← Geometry, Esc):
a full result view, the NEC Deck (raw source), the Average Gain Test, or
Segmentation Convergence. `WorkbenchLayout` keeps them all in one stack, so each keeps its
state while another is shown. The collapsible results column is on the right. The results (`ui/results`) are:

- `ResultsController`, which owns the displayed run, the compared run (the historical overlay,
  "Compare with run…" in the UI), the measurement, the stale flag, and
  the one selected solve and frequency (`ResultState`), and brings everything else up to
  date. It keeps the whole run and gives every view the selected solve
  (`analysis::resultForSolve`), the last by default; `SolveSelector` beside the frequency
  picks another and shows only when the run has more than one.
- `ResultsColumn`: `KeyNumberStrip` (the frequency selector and key numbers), the
  Compare / Compare with run… control (`HistoricalOverlayControl`), four `ResultThumbnail`s, and the More Views list.
- `ResultFullView`: one existing result view with all its controls in the center. The
  full views keep the last full run; only the Smith chart (`ui/analysis/SmithChartView`)
  also takes the live feedpoints (`ResultState::liveFeedpoints`, given while the last solve
  is shown) and marks them over that run's trace. Its arithmetic (Γ, SWR, return loss, the
  inverse, and the grid's circles) is the Qt-free `analysis/SmithChart`, which
  `standingWaveRatio` also uses, so the chart and the SWR plot agree; it also holds the
  zoom (`SmithView`: fit, zoom about a point, clamped to the whole chart). The view's range
  combo offers the bands of `analysis/FrequencyBands` (whose edges the sweep presets of
  `amateurBandPresets` share) that the shown solve reaches. `SmithChartWidget` draws only
  the points in range but reads out At: from all of them. The range is kept per model path
  for the session (`ResultsController::openModel` and `modelSavedAs` pass the path on).
- A measured `.s1p` file, the one **measurement**: the Qt-free `analysis/Touchstone` parses
  it and turns S11 into impedances with the file's reference, dropping (and counting) samples
  with no finite impedance and marking where the trace breaks (`gapBefore`); its
  `measuredSampleNear` decides which sample, if any, stands for At: (inside the file and
  within half the local sample spacing, dropped samples counting as neighbours; no
  interpolation). `ui/analysis/MeasuredData` loads
  it and remembers it per saved model in the settings, with where it was measured and the feed
  system recorded with it (`nec::feedChainFingerprint`: canonical lines in electrical order and
  their hash, kept for alpha.8's measured-through network; only the hash is compared now).
  `ResultsController` owns it as `ResultState::measured`, a `MeasuredState` (the file, Show,
  the recorded feed system) together with the model path it belongs to (`openModel`,
  `modelSavedAs`); no chart owns it. `ui/analysis/MeasuredMenu` is the one Measured ▾ (Load…,
  Show, Measured at, Info…, Remove), placed on the Smith chart and in the sweep plots' heading,
  both calling the controller's `MeasuredActions`; File › Load Measurement… calls
  `ResultsController::chooseMeasured`. Its Info… is a small non-modal `MeasuredInfoPopup` that
  closes with its view. The Smith chart draws the file whole, and `SweepPlotsView` its SWR and
  its R and X within the model's frequencies, in the column's thumbnail and the full view
  alike, every trace broken at dropped samples; `SweepPlotWidget`'s legend has one entry for
  it, which a click shows or hides everywhere. `measuredShownAs` says when a file measured at
  the radio is shown at the antenna, backed out through the current feed system: an estimate,
  so labelled, with a warning in the readout once the feed system differs from the one
  recorded. `analysis::finiteImpedance` keeps every impedance given to a plot finite.
- The feed system (balun, line and matching network between the feedpoint and the radio) is
  post-solve circuit math, tied to the deck but never given to a solver; its design, for
  this and the next pull requests, is `docs/design/feed-chain-order.md`. `model/FeedChain`
  holds it: one main line, and every part, the balun included, in `FeedChain::match`, each
  with its kind, place (feedpoint, along the line at a distance, radio), value, Q, line and
  a runtime-only id that equality ignores. `electricalOrder` sorts the parts by place and
  distance, list order breaking ties, and equality compares chains in that order; the line
  presets (datasheet Z0, velocity factor and two matched-loss points);
  `nec/FeedChainComment` reads and writes it as `CM NECWB feed` and `CM NECWB match` lines
  in the opening comment
  block (`withFeedChain` places them before `CE`, adding the block when there is none), and
  `NecSetupConverter` puts it in `ModelSetup::feedChain`; Model Check reports lines it
  cannot read. `withFeedChain` changes as few lines as it can: `readFeedChain` gives each
  line it read with its canonical text (`FeedChainRead::readLines`), a line that still says
  the same keeps its own text, a changed one is replaced where it stands and a new one goes
  beside its neighbours, whatever order the deck has them in. Each feed item is matched to
  its last line, which is the one that counts (earlier ones it overrides are left as
  written); match lines are aligned among themselves only, so their order in the deck, which
  is their electrical order, is kept. A loss line a preset line ignores is marked `ignored`
  and kept unless a loss line is written. The balun has two spellings: `feed balun … at=`
  for its legacy places (last at the feedpoint end, first at the radio end, placed there
  when all lines are read) and `match <place> balun` anywhere, in list order;
  `feedChainLines` uses the first where it applies unless the deck already uses the second
  (`FeedChainRead::orderedBalun`), so old decks keep their text. A balun line another one
  overrides, with a match spelling involved, is `ignored`, kept and reported. Model Check
  also reports parts along the line where it cannot hold them (`model::partWarnings`). A feed or match line it cannot read, such as one a newer Workbench
  wrote, is never changed, moved or removed. `normalizedDeck` strips every `CM NECWB` line, like `Z0`, so the solver input
  and `solverDeckIdentity` ignore them and editing the chain never makes results stale.
  The math is Qt-free in `analysis`: `TwoPort` (ABCD matrices: cascade, input and load
  impedance, power loss, ideal transformer, matched pad), `TransmissionLine` (R, L, G, C
  per meter from Z0, velocity factor and the √f + f loss fit, giving the complex Zc and
  propagation constant), `MatchNetwork` (each match part as a two-port, scaled by a fraction
  for drawing its path, and the inverse that finds the value reaching a dragged impedance)
  and `FeedChain` (`electricalSequence`: the parts from the feedpoint with the main line cut
  into slices at each part along it, the only order every result uses; each step's
  two-port, the balun's pad matched by its place; the path at one frequency step by step, the chain's two-port with the radio at port 1, forward
  and back between the planes, chain loss, and the fed source). `FeedPlanes`
  carries the chain, the plane shown and where a measured file was measured; it is
  `ResultState::feed`, which `ResultsController` owns (`setFeedChain` from the deck or the
  Feed page's live preview, `setPlanes` from the views' Show at combos (`addShowAtItems`) and the Smith chart's Measured ▾ menu, the
  latter remembered per model by `measuredFiles`). The Smith chart and `SweepPlotsView`
  move every trace through it, and `KeyNumberStrip::setFeedEnds` shows R, X and SWR at the end
  Show at picks, the other end's SWR and a chain loss of 1 dB or more beside it. The Feed row's page
  is `ui/setup/FeedChainEditor`: the source and the one main line on top, and below it
  `MatchNetworkEditor`, the physical network from ANTENNA to RADIO in electrical order
  (`analysis::networkRows`: the parts, the balun among them, and the main line's slices as
  read-only rows), labelled by family in that order (`model::partLabels`, which the Smith
  chart and the model tree use too), with the selected part's fields under it. Every list
  edit is made by part id in `model/FeedChainEdit` (add after the selection, remove, ↑/↓ with
  the neighbour at the same place and, at the edge of a place, to the next place along:
  Feedpoint, each occupied distance, Radio (`stepPart`), the place moved next to the line); a slice row
  selects the main line. The page owns the parts' ids: it sends its chain to `ResultsController::previewFeedChain`,
  which takes the ids of an equal chain (`model::adoptPartIds`), so the chart's paths carry
  them through any re-read of the deck. The page's `FeedSelection` goes to `ResultsController::
  setFeedSelection`, which has the Smith chart draw that part's path, or every slice, heavier;
  a click on a path or label selects it on the chart and goes back through `ResultsController::
  setFeedSelectedCallback` to `FeedChainEditor::select`, and Escape with no drag clears it from
  either side (the chart takes Escape from the view's Back shortcut only while something is
  selected); a drag on the chart selects the part it changed (`model::changedPart`). The page
  previews each change and commits one source edit when a field is left, a choice is made or
  editing pauses. The Smith chart draws `chainPath` at At:, each part in its family's colour
  (`ui/analysis/FeedPartStyle`: a light and a dark set, chosen by the chart's own Base, which
  the colours follow as it changes) with its label, an arrowhead at its radio end, and ANT and
  RADIO at the path's ends (on opposite sides where they meet). `layoutChart` reserves the
  readout's room beside or above the plot, from template lines so selection never moves the
  chart, and clips the chart's contents to the plot; a legend sits in a free corner, each path
  piece has a tooltip, and a one-time hint (`results/smithPathHintShown`) explains the path.
  Hover goes both ways without touching the selection: the chart's hovered piece goes through
  `ResultsController::setFeedHoveredCallback` to the strip and the Feed page's rows, and a
  hovered row comes back through `setFeedHighlight`. Under it, `NetworkStrip` shows the network in one line from
  `networkRows`, a chip per part. Hovering a chip lights its path; clicking one selects it by
  id, as a click on the chart does. The strip never takes a second line, scrolling sideways
  instead, and its **Parts** toggle collapses it to nothing. Its chips are shown as they are
  added: a child added to a visible parent stays hidden, and the layout ignores it. Image export adds the strip's text as a
  caption, and the readout a line for the selected part (Z in, Z out, its loss). Only the
  selected part shows its
  handles, a value circle at its end and, along the line, a position square at its start (the
  value's wins where they overlap, Shift the position's). `SmithChartView` snapshots the chain,
  the impedance before the part, the frequency and, for a position, the part's track when a
  drag begins, and works every step from that snapshot, so a live solve mid-drag does not move
  it. A value step goes through `elementForImpedance`. A position step projects the pointer's Γ
  onto the part's track (`analysis::positionTrack`: the real chain up to its lower limit, then
  the main line, as nothing else lies between its limits) within a quarter wavelength of where
  it is (`projectPosition`), so it follows the line's phase; `model::positionLimits` holds it
  between its neighbours, and `model::setPartDistance` moves only the dragged part in the list
  where a tie would otherwise cross. A track that moves Γ less than 12 px over half a wavelength
  (`positionSpan`) is a matched line: the square is hollow and does not drag. Each step's chain
  goes through `ResultsController::setFeedChainEditedCallback`, which hands it to `FeedChainEditor::setEditedChain` with a `ChainEditStage`
  (`ui/analysis/ChainEdit`). `SmithChartWidget` starts a drag only once the pointer has
  moved `QApplication::startDragDistance()` from a pressed handle, so a click changes
  nothing. It keeps the offset between the press and the handle's centre, and within the
  drag distance of the press it sends no target, for which `SmithChartView` sends the chain
  the drag began from: back where it started, a drag is exact, whatever the approximate
  inverse would give. While a handle is pressed an application event filter takes Escape
  (before the full view's Back shortcut and the properties pane) and cancels the drag; so do
  the window's deactivation, the chart being hidden and a move without the button held, so a
  lost release never leaves the filter installed. The editor
  remembers the exact value behind each box it shows (`showValue`/`valueOf`; the length
  likewise), so `chain()` gives back the deck's chain exactly, a pending edit included, and
  an untouched box never rewrites a rounded or clamped value. It
  snapshots its chain, the deck's modified state and any edit still waiting to be written
  when a drag begins; it previews each step, commits once when the drag ends with a change,
  and on Escape, or an end with nothing changed, restores the snapshot and writes nothing. A pending edit marks the deck modified
  at once, and `MainWindow::writeFile` calls `flush()` first, so every save writes it. During
  a drag `flush()` writes the chain the drag began from instead (a waiting edit included) and
  the drag carries on; the snapshot follows the deck's `modificationChanged`, so Escape after
  a save leaves it saved, and the release still writes one Undo step. The
  comment block a first feed line creates, `CE` included, is left out of the solver deck
  identity, and removing the last feed line removes the bare `CE` it added.
- `LiveSolve`, which solves a one-frequency copy of the deck in a temporary folder after a
  variable changes. Its result reaches the column only (`ResultsController::setLivePoint`):
  the column's state merges it into the run, while `data()`, the full view, exports,
  overlays and the run store keep the last full run. `~ResultsController` shuts it down
  (stopping every solver it started and dropping its callbacks) before the column that owns
  it goes, and `~LiveSolve` never calls back.

Thumbnails are compact instances of the existing views (`setCompact`). Every view
receives the same `ResultData`, which groups the radiation samples by frequency once,
so no view copies or rescans the run. `applyResultState` gives a view only what changed
since it was last updated, and the full view brings only the view on screen up to date;
the others catch up when they are shown. The 3D pattern's surface is drawn by
`RadiationSurfaceMesh` with `QPainter`, not OpenGL: one flat-lit patch per θ×φ grid cell in
Turbo colours, sorted far to near with the axis, wire and current lines cut into short
pieces among them, coarser while dragging a dense pattern;
`fitSurfaceView` fits the view to the pattern's projected bounds. `patternPlacement` centres
the pattern on the middle of the antenna's bounding box and sizes it by the antenna's largest
half-dimension, so an antenna raised or moved sideways keeps the same picture, and the fit
covers the pattern and antenna, not the origin. `FlowLayout` wraps a
row of controls that would otherwise widen a narrow view. Every picker of solved frequencies, listed low to high,
steps through `stepThroughFrequencies` (`ui/FrequencyStepping`): Up, Right and wheel-up go to
the next higher frequency, and a focused picker keeps the arrows from a view's own shortcuts.
The same file's `RuleStepSpinBox` gives the frequency form's Start, End and Step their step
rules. `guardWheel` (`ui/WheelGuard`) makes the spin and combo boxes of the setup and Feed
pages take the wheel only with the keyboard focus, so the wheel scrolls the properties pane. The **bottom panel** (`BottomPanel`)
along the bottom of the main window holds Problems, the Run log, Runs, and Raw output;
`WorkbenchStatusBar` shows backend, the selected and loaded result frequencies, run state,
and check counts as permanent fields; the model file is a normal field, which a temporary
message (`showMessage`) replaces while it shows, as QStatusBar paints one only left of its
first permanent field. Menus expose the complete command set.

Besides dialogs, the only windows of their own are the optimizer, its candidate review,
and historical Run Review, which is read-only so opening archived output cannot silently
replace the active editor. `retireOldSettings` runs its steps once per settings store, in
order of `ui/layoutVersion`: version 1 removes what the earlier separate windows and main
window state saved; version 2 drops a saved nec2c or OpenNEC path that is only what the
PATH gives, so the bundled engines are found first.

The historical-overlay controller selects at most one archived run (the "compared run": the UI
says "Compare with run…" so that "Measured" only ever means an analyzer file) and never changes
the active result; the results column's one Compare control decides whether to display it. Its feedpoints match the current run's by source and frequency
(`analysis::matchingReferenceFeedpoints`), the one rule for the overlay status, the sweep
plots and the Smith chart.

## Validation

Model checking runs after source changes and immediately before a solve. Blocking
syntax, field, ordering, expression, or reference errors prevent analysis and
optimization. Adequacy findings are warnings because their importance depends on
the model and engineering purpose.

Validation commands are grouped in the **Validate** menu. Static findings are listed
in the bottom panel's Problems tab under a note on the check's scope and target solver.
The Average Gain Test result and the segmentation-convergence workspace are center
views opened from their model-tree rows or the menu; the tree's Run starts a study
without changing the center.
The Run log remains execution UI rather than a validation result; durable runs are
reviewed through the Runs tab and the read-only Run Review window.

The static checker covers geometry/control-card ordering, segment length,
thin-wire ratios, source placement, adjoining segmentation, and large junctions.
Average Gain Test and segmentation convergence are solver-backed studies with
their own archived artifacts; they are not inferred from static checks.
An AGT run's `agt.json` (`ui/analysis/AverageGainArchive`) holds the frequency and
environment from the start of the test and, once it completes, the assessment: average
power gain, expected and normalized gain, gain adjustment, solid angle and the
classification as a stable id (`analysis::averageGainClassificationId`; version 1 stored
the English display name, which still parses). Run Review shows that stored assessment as
it was, so a historical run never changes when the classification rules do; only an
archive without those values is recalculated from its `model.out`, and the status line
says so.

Automatic Segmentation is an explicit preview-and-apply operation. It changes
`GW` segment counts and remaps supported `EX`, `LD`, `TL`, and `NT` attachments by
relative wire position in one undoable edit. Unsupported attachment forms block
the operation rather than being guessed. `nec::planSegmentationEdit`
(`src/nec/SegmentationEdit.h`) builds the whole edit from the authored source once:
which wires are skipped because a field they need is symbolic, the edited deck, and
the attachments that deck gives. Marked sources are placed by resolving the edited
deck, the same placement solving uses. The dialog previews that plan and Apply
pushes its source unchanged, so the two cannot disagree.

## Symbols and Solver Decks

Workbench `SY` expressions are solver-independent. The core resolver supports
earlier symbol references, parentheses, arithmetic operators, 4nec2's one-value functions
(`sin`, `sqr`, `log10`, ...; angles in degrees) with `sqrt`, `atan`, `asin` and `acos`, and
a built-in `pi` that an `SY pi=` replaces. A function outside its domain, an unknown
function and a wrong argument count are expression errors, so the field is never resolved;
`nec::expressionFunctionNames` gives the cell completer its list. A run archives:

- `model.source.nec` — the authored source, including symbols
- `model.nec` — the generated numeric deck sent to the solver

Workbench-only compatibility cards are normalized or removed at this boundary
when required by a strict NEC-2 backend, and so are 4nec2 `'` comments. The active
source is never replaced by the generated deck.

The resolver (`nec/NecSymbolResolver`) requires an expression in a card's NEC integer
fields to come to a whole number, and places voltage sources marked `' necwb:at=P%`
(`nec/SourcePositions`): it converts the resolved geometry, finds the segment at that
point with `model::placeAlongWire`, and writes it into the resolved and generated decks.
Every consumer of a resolution, including optimizer candidates and convergence studies,
therefore sees the same segment. Model Check reports a mark that cannot be placed.
`MainWindow::applyGeometrySource` passes each edit through `refreshSourcePositions`, so
the authored segment field stays current for other programs in the same undo step. The
optimizer finds variables that reach integer fields with `wholeNumberFieldReached` and
allows them only in a Parameter Sweep whose values keep those fields whole.

Quick sweeps and custom pattern-frequency plans also operate at this boundary.
They alter only the generated deck and retain the authored model unchanged.

## Solver Integration

The selected backend identifies a process protocol, not merely an executable name:

- `nec2c` uses attached input/output arguments.
- OpenNEC uses positional input with original-format output options.
- 4nec2 NEC2dXS receives filenames through standard input. Its generated numeric deck
  uses canonical space-delimited fields so direct execution never depends on the full
  4nec2 application's input preprocessing or on unsupported tab separators.

All adapters feed the same run store and backend-neutral result model. Solvers are
always separate processes, so a crash cannot take the application down, `SolverProcessRunner`
can always stop one (terminate, then kill), and several could run at once.

Every workflow that solves a deck (Run, Quick Sweep, the Average Gain Test, the optimizer
baseline, Find Sampled Peak, Live, optimizer candidates and convergence steps) goes through
one solve step, `ui/analysis/SolverRun`: `prepare` writes `model.nec` formatted for the
backend (and `model.source.nec` when given) and builds the command; `start` runs it; on
`finished` it has read `model.out` (only after a clean exit) and checked it with the Qt-free
`analysis::evaluateSolveOutput` against what the workflow states it needs (`SolveNeed`):
any report (candidates, whose objective then decides), usable results (Run, Quick Sweep,
Live), feedpoints or radiation (the baseline), a multi-sample peak (Find Sampled Peak), an
average gain reported or integrated from the pattern (the AGT), or a feedpoint near a
frequency (convergence); candidates and convergence keep only the deck's last solve. An empty
report never meets a need. Each workflow keeps its own scheduling, cancellation, run records
and messages.

The main window's own solves (Run, Quick Sweep, the Average Gain Test, the optimizer baseline
and Find Sampled Peak) share one solver slot, owned by `ui/analysis/AnalysisRunCoordinator`.
MainWindow decides whether a workflow may start, asks its dialogs (`QuickSweepDialog`,
`AverageGainDialog`), resolves the deck and calls the coordinator's starter for that workflow.
The coordinator builds the solver input, creates the run record and folder, writes the deck
through `SolverRun`, keeps the Run log, `run.log`, the Runs row, the raw output and the
status bar's activity, decides the run's status, and writes the AGT's `agt.json`. A run whose
preparation fails (folder, deck files, archive or command) has its folder removed, so it
leaves no record and no Runs row. MainWindow presents what the coordinator reports: finished
analysis results in the results column, the AGT view and tree state, and the optimizer's
baseline and sampled peak.

The packages bundle two engines, nec2c 1.3.3 (the default) and OpenNEC 2.5.1 (`onec`),
each built from a pinned upstream commit in CI by one set of scripts in
`packaging/engines`: `build.sh` (check out the pin, run the engine's recipe, write the build
information), `run-decks.sh`, `source-archive.sh` (the pinned source, the scripts and a
`BUILDING.txt`), `check-imports.sh` and `runtime-notices.sh`. Each engine's folder holds its
pin (`engine`: repository, commit, version, the upstream release when the pin is a beta, such
as `b1`, executable, how Workbench runs it) and its
`recipe.sh`; nec2c's also holds the MinGW-w64 compat headers and the autotools reference
build. OpenNEC is built with its own Makefile as `BACKEND=original OPENMP=0 RELEASE=1`: its
built-in matrix code, since the Makefile's default backend links any BLAS it finds, and no
OpenMP; on Windows also `STATIC_LINK=1`, as onec uses pthreads. `packaging/decks` holds the
extra decks for the result checks, the skip list and `engine-differences.txt`. `build.sh`
writes `<executable>-build.txt` beside the executable with the version, release, commit, compiler,
how it was built and the executable's SHA-256. `ui/SolverLocator` keeps one table of the
engines (id, name, executable, version option, bundled) and finds each engine's executable
afresh at every start: the path the user chose, else a copy in `solvers/` beside the
executable (the home of bundled engines: the Windows ZIP's `solvers/`, the AppImage's
`usr/bin/solvers/`), else beside it, else the PATH. It reads a bundled build's version from its
build information only when the file name, the information's name and the SHA-256 all
match, so another build in its place is never taken for it, and asks other builds (`nec2c
-v`, `onec --version`) in the background, cached by engine, path, size and modification
time. The engine list labels every engine at once (`solverLabels`): "nec2c 1.3.3
(bundled)", "OpenNEC 2.5.1 (bundled)" (a beta's release word, such as `b1`, from the build
information, as onec's `--version` answer is the same for every beta of a version), or a user's build by its own version answer.
`ui/SolverSettings` is the only writer of the engine settings: it saves the chosen engine
and only paths the user typed or browsed to, never a bundled engine or a path in a mounted
AppImage (`$APPDIR`, `/tmp/.mount_*`); a path the user picked inside the application folder
(their own engine in a portable Windows folder's `solvers/`) is saved relative to it and
made absolute again when read. A chosen path that has gone is reported, never replaced.
Run records keep the engine version and path.

CI checks each unpacked package with two hidden options, both on throwaway settings.
`nec-workbench --startup-check` starts the application normally and quits once the main
window is on screen, printing the platform plugin and the Qt version in use (Windows
natively, the AppImage under Xvfb with `xcb`); a missing platform plugin fails it.
The startup check also prints the bundled engines by their build information, which CI
compares with the pins. `nec-workbench --package-check` (no window) finds each bundled
engine, reads its version from its build information and solves with it, finds the shipped
examples (inside the package or install prefix) where
`ui/ExampleLocator` (File › Open Example…) looks for them (`examples/` beside the executable, else
`../share/nec-workbench/examples`, else `./examples` in a source tree), solves
`2m-3-element-yagi.nec` from there with nec2c, finds the user guide and the two pages it links to where
Help › User Guide looks (`doc/` beside the executable, else `../share/nec-workbench/doc`;
CMake installs exactly those three from `docs/`, and Help opens this version's guide on
GitHub when there is none), draws a toolbar SVG icon at 64 px through Qt SVG's icon engine
and compares it with Qt SVG's own rendering (so it runs with the platform plugin, on xcb
under Xvfb on Linux), and stops long runs with Stop and with a timeout. CMake requires Qt
SVG, which Workbench links, so both packages carry its icon-engine plugin. CI
also compares the packaged nec2c's output with a reference build's, as text; each packaged
engine's with the same engine rebuilt offline from its release source archive
(`BUILDING.txt` in it); each engine's Windows build's parsed results with its Linux
build's; and OpenNEC's with nec2c's, on each platform (`necwb_engine_check`, `engines.yml`).
The engine comparison measures impedance against |Z| and fails on any deck that differs
and is not in `engine-differences.txt` with its reason, or is listed and agrees. The list
excuses only values that differ: an output that is missing, empty or without results, or two
outputs with different numbers of results, fail in every mode, listed or not
(`necwb_engine_check_tests`).

The Windows ZIP carries the Visual C++ runtime DLLs that Workbench and Qt import,
app-locally beside `nec-workbench.exe`, copied from the redistributable folder of the MSVC
toolset that built it (`packaging/windows/bundle-msvc-runtime.ps1`), so it runs on a
Windows without the Visual C++ redistributable. `packaging/windows/check-imports.ps1` reads
every executable's and DLL's imports in the unpacked ZIP with that toolset's dumpbin and
fails on any DLL that is neither in the ZIP nor part of Windows; the Visual C++ runtime
never counts as part of Windows, though the CI machine has it installed. The bundled
engines, `solvers/nec2c.exe` and `solvers/onec.exe`, must be there and import Windows DLLs
only.

Each package's `THIRD_PARTY_LICENSES.txt` is the repository's (nec2c, OpenNEC's MIT
license, GPL-3.0 text) plus,
on Windows, the MinGW-w64 runtime notices, plus a section generated from the deployed
files by `packaging/qt-notices.py`: the Qt version, libraries, plugins and translations,
the third-party code in those Qt modules from the exact Qt source's `qt_attribution.json`
files, their license texts (LGPL-3.0 first), the Qt source download, and on Linux every
other library linuxdeploy bundled with its Ubuntu package and copyright file, and on
Windows the Visual C++ runtime under the Visual Studio redistribution terms. It fails on
any file it cannot account for, and CI fails when the notices do not name the Qt version
the startup check reports.

CMake is the one source of the version: it writes `necwb-version.txt` into the build tree,
from which the packaging workflows name the packages
(`NEC-Workbench-<version>-x86_64.AppImage`, `NEC-Workbench-<version>-windows-x64.zip`), and
the Windows executable's version resource (`packaging/nec-workbench.rc.in`). A pushed
`v<version>` tag runs `release.yml`: it calls both packaging workflows, then `engines.yml`
with `packaged: true` to compare the engines taken out of the two packages, and only when
all pass publishes the release with the packages, the nec2c and OpenNEC source archives, a
`SHA256SUMS.txt` of those files and `docs/release-notes/<tag>.md`, through
`packaging/publish-release.sh` (a draft first; a re-run resumes a draft for the tag when
its files match, and never changes a published release). Runs for a tag never overlap. A
`-dryrun` tag or a manual run lists the files instead.

Solver execution is asynchronous and supports live output, cancellation, and a
timeout. Every run receives a unique durable directory containing source,
generated input, output, logs, and versioned metadata. Startup discovery rebuilds
the Runs list from those directories and marks interrupted records appropriately.

Completed runs also index the metadata needed for optimization baselines: a
normalized solver-model fingerprint, backend, reference impedance, impedance
frequencies, and exact radiation sample-grid fingerprints. The model fingerprint
ignores comments, formatting, and temporary `FR`/`RP`/`XQ` requests while retaining
solver-effective model values. Core compatibility logic distinguishes model,
backend, impedance, frequency, and radiation-coverage mismatches; the optimization
workflow can therefore reject stale or incomplete baselines without relying on a
filename or whichever historical result happens to be displayed.

## Requests and Frequency Plans

The authored model may contain an ordinary `FR` sweep and one or more result
requests. Workbench can either retain that native sequence or generate explicit
single-frequency request groups for selected frequencies or custom ranges.

This permits impedance across a broad sweep while calculating expensive radiation
patterns only where requested. Generated request policy is recorded with the run;
it does not rewrite the authored cards.

Request-frequency state belongs to the active model session. A newly opened model
starts in native `FR` mode and seeds its optional single, selected, and continuous
controls from that deck. Routine rechecks preserve user changes; opening another
model establishes a new request-frequency state.

## Result Model

The output parser produces backend-neutral frequency, feedpoint, current, and
radiation records. Views consume these records rather than reparsing output.

A deck can solve the same frequency more than once. The parser numbers each distinct
solution as a solve (`solve` on every record, `analysis/SolveGroups`): a block of input
parameters and currents at a frequency the current solve already has is the same solution
printed again when every row both printed agrees (feedpoints by tag and segment, currents
by NEC's absolute segment), and is merged into it; otherwise it starts a new solve. A
block at a new frequency starts a new solve only after the solver echoed a card that
changes the model (`LD`, `EX`, `GN`, `GD`, `TL`, `NT`, `EK`, `KH`, `NX`); those cards name
the solve ("after LD, EX"). A pattern belongs to the solve before it, and `patternIndex`
counts the tables at a frequency over every solve. `resultForSolve` gives one solve as an
ordinary run, and `lastSolve` the model as the deck ends, which overlays, the optimizer,
convergence studies and live points use.
`changesModelBetweenSolves` finds such decks before a run from the same card list: a
model-changing card between two execution cards (`XQ`, `RP`, `NE`, `NH`). One before the
first or after the last does not count (`EN` only ends the run). nec2c starts a new group of
`LD`, `EX` or `NT`/`TL` cards after any other card and drops the cards before it, so a
workflow that strips the deck's `FR`/`XQ`/`RP` cards (`isReplacedRequestCard`, the list
every request builder uses) and inserts its own would merge two groups into a model the deck
never solves: two configurations, or, in a deck that solves once, an `FR` between two groups
(`groupJoinedByRemovingRequests`; the Average Gain Test also replaces `GN`).
`checkRequestRewrite` combines the two. Quick Sweep, Live, the Average Gain Test and the
optimizer (baseline, candidates and Find Sampled Peak) refuse these decks with the reason
(`requestRewriteReason` in `ui/analysis/AnalysisReadiness`, which also holds the Run, Quick
Sweep and AGT readiness lists); a pattern-frequency plan runs them as written
(`prepareSolverInput`). Run without a plan and convergence keep the request cards in place and
are unaffected. Archived runs are parsed again from their
output, so older runs gain solves without a format change.
A solve that exits cleanly with none of them (`analysis::hasUsableResults`, the
`UsableResults` need of the shared solve step) reports that the solver produced no readable
results: a live solve adds no live point, and a full run is recorded as failed and leaves the
shown run in place.

- Impedance and SWR share the model reference impedance (`Z0`/`ZO`, default 50 Ω).
- Current results retain wire, segment, complex current, magnitude, and phase. The
  tag-relative segment comes from the output's SEGMENTATION DATA table, so rows that a
  `PT` card filters keep their numbers; without the table, rows are counted per tag.
  `analysis/SegmentCurrentDisplay` prepares them for drawing: it orients straight
  wires toward +X, +Y, or +Z (adding 180° where NEC's end-1-to-end-2 direction runs
  the other way), references phase to the first feed current, and computes the
  instantaneous current over the RF cycle. `displayedCurrentsAt` picks one frequency's
  currents; the Currents view (Antenna tab and table) and the geometry views' Currents
  colouring all consume it. The geometry views take the results column's state through
  `ResultsController::setColumnChangedCallback`, so they follow the selected frequency and
  live points, and draw the wires plain while that frequency is stale.
- `ui/ColorScale` holds the one magnitude scale (Turbo) and its legend, used for radiation
  gain and for current on the wires in the 3D pattern and the geometry views. A selected wire
  with currents shown keeps its current colours at full width inside a white ring and a rim
  in the text colour (`GeometryInteractionView::drawSelectionHalo`, 2D and 3D alike), so
  even the darkest current colour stays visible.
- Radiation datasets retain their frequency and request identity.
- `analysis/GainDirection` turns NEC θ/φ into elevation/azimuth and formats every
  displayed gain, cut name, reference level, and F/B or F/R definition, so widgets
  never compose that text themselves. `analysis/PatternRequests` builds the RP
  presets (5° grid, azimuth cut at an elevation, elevation cut through an azimuth,
  cuts through a peak). The Requests editor, the optimizer's rear-hemisphere grid, and
  Find Sampled Peak all use them.
- Historical views use the archived generated deck for the matching antenna overlay.

Directional metrics share one non-widget implementation. Forward gain uses an
explicit spherical direction. Every F/B uses one back direction, the same elevation
at the opposite azimuth, which specified-direction requests sample explicitly and
tracked cuts contain; missing coverage produces an unavailable value rather than a
substitute. F/R compares the forward sample with the strongest sampled response in the
rear half of the requested cut. The user guide's [Radiation](user-guide.md#radiation) section
defines each case.

## Optimization

All optimization methods use a shared candidate evaluator. It:

1. Applies selected `SY` values.
2. Resolves and validates a numeric deck.
3. Generates only the requests needed by the objective.
4. Runs the configured external solver.
5. Parses candidate results.
6. Produces one lower-is-better objective score and its criterion breakdown.

Parameter Sweep, Adaptive Optimize, Nelder–Mead, and Differential Evolution differ
only in how they propose bounded candidates. They share variables, frequency plans,
objectives, artifacts, cancellation, and result presentation.

Each objective criterion independently defines a goal, target or threshold when
needed, weight, and reduction across frequencies. Candidate results retain the raw
per-frequency measurements, reduced values, extrema, and weighted contributions so
the ranking remains inspectable rather than a black box.

Broad model radiation requests are omitted from ordinary impedance-only candidates.
Directional objectives generate focused samples at each study frequency, reducing
solver work while preserving the stated metric definition.

An optimization baseline is a durable analysis of the actual current model, not an
optimizer candidate. Baseline identity and coverage are modeled independently from
the results column's optional historical overlay so those two comparisons cannot
silently replace one another. When the current study lacks a compatible baseline,
the optimization workspace requests one through the main window's run coordinator
with an optimization-specific generated deck containing only the study frequencies and
objective-required outputs. It then begins candidate evaluation only after the run is
parsed and indexed. This internal run is archived but does not replace the active
live-result state.
Directional baseline compatibility compares the exact generated theta/phi request
grid, not only the presence of radiation data at a frequency. This keeps candidate
overlays and directional objective reductions on the same sampled cut.
The optimization session stores the baseline run ID; historical session review loads
that archived result without replacing the active model's live-result state.

Candidate comparison is owned by a focused panel inside the reusable candidate-review
window, leaving the main evaluation table and search-progress plot
uncompressed. It reuses the normal SWR/impedance and 2D-pattern views, placing the
compatible baseline behind the selected candidate as a labeled dashed series. The
core fingerprint and coverage evaluator is Qt-free; widgets only present its status
and data. Optimization candidates are not injected into the results column;
their historical-overlay controller remains exclusively run-to-run comparison.

The optimization workspace resolves and fingerprints the active deck once per model
change, and keeps the latest pattern's peak and tracked-cut metrics until a new
pattern arrives, so frequent readiness refreshes and objective-preset changes do not
re-parse source or rescan large patterns.

The optimizer lives in `OptimizerWindow`, a top-level window with no parent, so it and
the main window come to the front independently; MainWindow owns it, closes it when it
closes, and shares Save, Undo and Redo with it. Closing it only hides it, keeping the
`OptimizationWorkspace` and any running study. It saves its geometry under
`optimizerWindow/geometry`; with none saved, or none on a connected screen, it opens at
about 80% of the main window on another screen, else beside the main window, else over
its right-hand side. In a narrow window its setup stacks above its results in a vertical
scroll area. A study evaluates the source captured when it started; edits of
the same model keep its candidates, and a new or opened model clears them. Applying a
candidate to a model that changed since the study started first asks, listing the
differences from `nec::describeSourceChanges` (variables, and card fields paired by an
alignment of the card sequence), which ignores the optimized variables' values.

Applying a candidate is an explicit source edit to active `SY` definitions. It is
undoable and does not mutate archived candidate artifacts. Applying and running
then uses the normal analysis pipeline to create an ordinary result.

## Persistence and Presentation

`QSettings` stores window state, display preferences, the chosen engine and the
executable paths the user picked, using the platform's normal user settings location. Run artifacts remain in
the application's local data directory.

Common numeric presentation is centralized in `ui/DisplayFormat.h`. The card tables
and Wires use `CompactNumberDelegate` to show long numbers at 6 significant figures
while editing starts from the exact source text. Display rounding never changes
source text, archived solver output, exports, or internal calculation precision.

See the [Roadmap](roadmap.md) for planned work and the
[NEC Card Support](nec-card-support.md) matrix for card-level behavior.
