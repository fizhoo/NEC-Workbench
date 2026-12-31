# NEC Workbench User Guide

NEC Workbench runs in one resizable main window. A toolbar runs across the top. With a
model open, the **model tree**, the **variables** with their sliders, and the
**properties pane** for what is selected form the left column; the **geometry editor**
fills the center (or, in its place, the **NEC Deck**, a full result view, or a
validation study); and the
**results column** on the right shows the key numbers and live result thumbnails. A
bottom panel underneath holds Problems, the Run log, Runs, and Raw output. Controls
provide tooltips; this guide
focuses on workflow and behavior that is not obvious from an individual control.

## Getting Started

1. Create or open a `.nec` model from the start panel, the toolbar, or the File menu.
2. Edit wires in the geometry editor or the properties pane, and cards in the **NEC
   Deck** (Deck in the model tree).
3. Click Frequency, Ground, Requests, Z0, Sources, Loads, or Feed (the balun, coax and
   matching parts to the radio) in the model tree to set them up in the properties pane,
   and pick the engine in the list beside Run.
4. Run **Check Model** (`F7`) and resolve the blocking errors listed under **Problems**.
5. Select **Run Analysis** (`F5`).
6. Read the key numbers and thumbnails in the results column; click a thumbnail to
   open that view in the center. Use the **Runs** tab and Run Review for archived
   input and historical raw output.

### Calculation Engine

NEC Workbench comes with two engines, so it runs out of the box: there is nothing else to
install or configure.

- **nec2c 1.3.3**, the default: the C translation of NEC-2.
- **OpenNEC 2.5.1** (`onec`): a maintained NEC-2
  descendant that also accepts the 4nec2 extensions it implements. The bundled build uses
  OpenNEC's own matrix code, without BLAS and without OpenMP, so it needs no other libraries
  and gives the same results on Windows and Linux. It agrees with nec2c on the example
  models and the result-check decks, including `GM` cards with repeated copies, except
  that with lumped coil and trap loads (`LD 0`, `LD 1`) the feed impedance can differ by
  a fraction of a percent; SWR still agrees to two decimals.

Each is a separate program shipped with Workbench (on Windows `nec2c.exe` and `onec.exe`
in the `solvers` folder beside `nec-workbench.exe`, and in the AppImage's `solvers` folder), run
once per analysis, so a solver crash or error never takes Workbench down and **Stop**
always ends a run. The engine list beside Run shows them as **nec2c 1.3.3 (bundled)** and
**OpenNEC 2.5.1 (bundled)**, the versions read from the build information shipped beside
each; hover the list to see the version, commit and executable of the engine in use.
Choose OpenNEC there to use it; nec2c stays selected until you do.

To use your own build of an engine, such as an OpenNEC built with BLAS (OpenBLAS, MKL or
Accelerate) and OpenMP, which is much faster on large models, build it as OpenNEC's README
describes, then choose **Configure…** in the engine list, pick **OpenNEC** and type or
browse to your `onec`. The list then labels it by its own `--version` answer, such as
**OpenNEC 2.6.0**, never as bundled; clear the path to go back to the bundled OpenNEC. The
same works for your own `nec2c` and for **4nec2 NEC2dXS**. Workbench
looks for each engine's executable in this order: the path you chose, the copy that
came with Workbench (in the `solvers` folder beside it, then beside it), then the
system PATH. Only a path you type or browse to is saved; a found one is looked up again at
each start, since a Linux AppImage mounts at a new place each time and a Windows folder
can move. You can put your own engine, such as `Nec2dXS1k5.exe`, in the Windows folder's
`solvers` folder and browse to it: Workbench remembers it relative to its folder, so it
still works when you move the folder. The bundled engines and paths inside the AppImage are
never saved. Clear the path to go back to the bundled engine. If a path you chose no longer
exists, Workbench says so in the status bar and under **Problems** rather than switching
to another engine. The **Run log** starts with the engine, its version and its path,
and each run records the engine version it was made with. **Help → About** lists the
bundled engines' versions.

NEC-4 and NEC-5 are licensed programs that Workbench does not ship; support for running
a copy you supply is planned.

The selected backend also controls compatibility validation. **NEC-2 / nec2c**
uses strict original NEC-2 card rules, while **OpenNEC** accepts the verified
4nec2 extensions that it implements. Workbench always resolves `SY` symbols and
formulas into a numeric generated solver deck while preserving the authored source.
The **Problems** tab identifies backend-specific incompatibilities and links back to
Solver settings (**Solver…**); **Deck…** shows the numeric base deck used for
execution.

The **4nec2 NEC2dXS** adapter launches the calculator executable directly. Features
normally preprocessed by the full 4nec2 application, beginning with `LD 6` LC traps,
remain blocked until equivalent Workbench conversion is available. Workbench writes
the numeric NEC2dXS solver copy with canonical space-delimited fields because the
calculator's NEC-2 reader does not recognize tab characters as field separators.
Authored tabs, commas, spacing, and comments remain unchanged in `model.source.nec`;
only the archived `model.nec` sent directly to NEC2dXS is normalized.

## Application Layout

The main window is a normal resizable, maximizable window. The first time it opens it
takes about 85% of the screen, centered; after that it reopens where you left it.
The model tree and properties pane are the left column, the geometry editor or a full
result view fills the center, and the results column is on the right. With no model open,
the center shows the start panel at its top: **New**, **Open…**, **Open Example…**, and the
recent models with their folder and when each was last opened (double-click one to open
it).

**File → Open Example…** (also on the start panel) lists the examples that come with
Workbench (the `examples` folder beside `nec-workbench.exe` on Windows, inside the AppImage
on Linux). An example opens as an untitled copy, titled for example *20m-moxon-rectangle
(example)*: the shipped file is never changed. You can look at it and run it, then open
something else without being asked to save; once you edit it, Workbench asks before you
leave it. **Save** on a copy works like **Save As**, starting in *NEC Workbench* in your
Documents folder (created when needed) with the example's file name. An example is not
added to **Open Recent** until you save it, and is not reopened at the next launch.
The examples also include a real analyzer measurement, `80-6 ocfd measured.s1p`, of the
antenna in `80-6 ocfd fence sloper.nec`; it loads with **Measured ▾ → Load…** rather than
Open Example. See
[Comparing with an analyzer measurement](#comparing-with-an-analyzer-measurement).

At launch Workbench reopens the last model you had open. Turn this off with **File →
Reopen Last Model at Startup**, or hold `Shift` while it starts to skip it once. If that
file is gone, or it did not finish opening the last time, Workbench starts with no model
and says why in the status bar. Drag the thin handles
between them to change the columns' widths, which are remembered; the left column is
460 px wide by default and between 360 and 600 px. Drag the results column shut, or use
**View → Results Column** (`Ctrl+Shift+R`), to collapse it. The bottom panel spans the
full width underneath.

The toolbar holds **Open** (its arrow lists recent models), **Save**, the calculation
engine, **Run** (`F5`), **Stop**, **Sweep**, **Check** (`F7`), and **Optimize**. Choose
**Configure…** in the engine list to set the engine's executable. `F5` and `F7` work
from anywhere in the main window, including the model tree and the properties pane.

Every view shown in the center in place of the geometry has a **← Geometry** bar across
its top; it and `Esc` go back. Each view keeps its state while another is shown, so
opening it again finds it as you left it. The optimizer, its candidate review and
Historical Run Review are separate windows.

### Bottom Panel and Status Bar

The bottom panel has four tabs: **Problems**, **Run log**, **Runs**, and **Raw
output**. Collapsed, it is just its tab strip. Click a tab to open it, click the open
tab to collapse it again, or use **View → Bottom Panel** (`Ctrl+J`). The panel opens
inside the window; drag its top edge to change its height. It remembers its tab,
height, and collapsed state.

The panel opens by itself when a model check finds errors (Problems) and when a solver
run starts (Run log). After a successful run it collapses again if it was collapsed
before the run; after a failure it stays open.

The status bar shows the model file, the solver backend, the selected frequency and the
range of the loaded results, the run state (idle, running with elapsed time, done, or the failure), and the
model check error and warning counts. Click the counts to open Problems.

The menu bar holds the complete command set. Important actions include:

- **File → Open Recent** (`Ctrl+Shift+O` pops the list up at the mouse)
- **View → Results Column** and **Bottom Panel**
- **View → Problems**, **Run Log**, and **Raw Output**
- **View → Workspace Density** and **Reset Layout**
- **Model → Geometry Editor**, **NEC Deck**, and **Automatic Segmentation**
- **Validate → Check Model**, **Average Gain Test**, **Segmentation Convergence**,
  and **Average Gain Result**
- **Run → Run Analysis**, **Quick Frequency Sweep**, **Stop**, and **Optimize**
- **Run → Review Run History** (the Runs tab), **Run Log**, and **Open Run Folder**

Workspace Density offers Compact, Standard, and Spacious spacing without changing
the application font size. Use Compact on smaller displays.

## Model Tree and Properties

The left column shows the model tree, the variables, and the properties pane.

The tree lists **Frequency**, **Wires**, **Sources**, **Loads**, **Trans. lines**,
**Networks**, **Ground**, **Requests**, **Z0**, **Feed**, **Other**, **Variables**, **Deck**,
and **Validation**. Frequency, Ground, Requests, Z0 (the reference impedance SWR is
measured against) and Feed (the feed system to the radio) show their values, such as
"144–148 MHz · 41 pts", "Free space" or "4:1 · 66 ft RG-213"; the groups show their counts. Hover a row for the details. A group with nothing in it is one
dim line. Right-click **Wires**,
**Sources**, **Loads**, **Trans. lines**, or **Networks**, or any row in them, and choose
**Add** to add one; its row opens selected in the group's table. Expand a group to see its wires, sources,
loads, lines, or networks. Selecting a wire in the tree selects it in the geometry views,
and selecting one in geometry selects it in the tree. Right-click **Properties…** in
geometry selects the item and moves the keyboard into its table.

The properties pane holds one page at a time: a group's card table, a setup page, or the
Parameters table for **Variables**. The tree is as tall as its groups and the two
Validation studies, in whole rows, up to about 40% of the column. It keeps that height
while you expand groups or select items, so the pane below never moves. The variables
show all their rows when the pane's page leaves room for them, and otherwise keep at
least about 25% and scroll; the pane takes the rest. With nothing in the pane, the
variables sit right under the tree and the space below them stays empty. New and Open start with nothing selected and the pane empty; Revert to Saved keeps
the selection when its item is still there.

Selecting the **Wires**, **Sources**, **Loads**, **Trans. lines**, **Networks**, or
**Other** group shows that group's card table in the pane and folds the variables while it
shows. Whenever the pane's page is wider than the column, such as a wide table or the
Requests page, **⇔** in the pane header widens the column so the whole page fits, up to
about 65% of the window, narrowing the results column first; the geometry stays on screen.
Click **⇔** again, or select a page that fits the column, to put the column back.

The card tables are the only editors of their items. Clicking a table row selects its item
in the tree and geometry; selecting an item in the tree or in geometry shows its group's
table with its row selected and scrolled into view. An arc or helix is its `GA` or `GH`
row in the **Other** table. Double-click a cell to edit it; `Enter` on a row opens
nothing. Right-click a wire in geometry to add a source or a load, or pick a transmission
line's two ends; the new item's row is selected in its table.

The line under each table explains the selected row: a wire's diameter (and AWG gauge),
length, and the segments it shares; a source's volts as magnitude and phase; what shares a
card's segment, such as "Wire tag 1, segment 11: EX 1 drives this gap". With a row
selected, the Sources and Loads headers name that row's fields for its type: a type 5
load's **R Ω** column reads **σ S/m**, a plane-wave source's **Real V** reads **θ °**, and
fields the type does not use read **Unused**. Editing a cell rewrites only that field; the
others keep their symbols, exact values and spacing.

### Variables

Each `SY` variable written as a plain number has a slider, a number box, and **⋯** to set
the slider's range; a variable written as a formula shows its value. While you drag a
slider, type a value, or step with the arrow keys, the wires in every geometry view follow
the new value; the deck is not changed until you let go or commit the value, and then the
`SY` card changes once, as one undoable step. The model is checked again and results are
marked stale. A result view in the center, such as the Smith chart, stays there, so you can
watch live values on it; from any other view the center returns to the geometry. The geometry keeps its zoom; only opening a model, New, Revert to Saved and
**Fit** fit it.

**Live** (on by default, remembered) also solves each committed value at the selected
frequency, or at the sweep point nearest the band center before any run. The key numbers
and the pattern and current thumbnails for that frequency update; the SWR sweep, the band
minimum and peak, and other frequencies stay as the last full run and are marked stale.
Picking a stale frequency in the strip with Live on solves that one too. A live solve works
on a temporary copy of the deck with one frequency and the RP cards kept: it never changes
your deck, never appears in Runs, and is display-only, so the full result views, their CSV
and image exports, Run Review and the compared run always use the last full run; only the Smith chart
marks live points over it. A new value
cancels a live solve still running; one taking over 2 s shows in the status bar. `F5`
always runs the whole sweep. With Live off, a committed value is only written and checked.

Click the **VARIABLES** header to fold the section to one line, keeping **Live** and
**Reset**; click it again to unfold. The choice is remembered. When a form in the pane is
too tall for the column, the variables fold while it shows and unfold when it closes,
unless you folded them yourself.

**Reset** puts every variable back to its value when the model was opened, saved or not;
one added since goes back to the value it was created with. It is one undoable step; its
tooltip lists what would change.

A slider spans the optimizer's minimum and maximum for a variable ticked **Use** in
Optimize, and otherwise ±25% around the value it had when first shown (−1 to 1 at zero).
Setting a range with **⋯** also sets the optimizer's minimum and maximum for that
variable. Ranges are kept for the session, not saved with the model.

#### Expressions, Functions and pi

An `SY` value or a card field can be an expression: numbers, variables, parentheses,
`+`, `-`, `*`, `/` and `^`, and these functions, written as in 4nec2 so a deck moves
between the two unchanged. Each takes one value in brackets, `sqr(leg^2 - drop^2)`; names
are not case sensitive.

| Function | Gives |
|---|---|
| `sin(x)`, `cos(x)`, `tan(x)` | sine, cosine, tangent of an angle in **degrees**: `sin(30)` = 0.5 |
| `atn(x)` | arctangent, in degrees: `atn(1)` = 45 |
| `sqr(x)` | square root |
| `exp(x)` | e to the power x |
| `log(x)`, `log10(x)` | natural log, base-10 log |
| `abs(x)` | absolute value |
| `sgn(x)` | −1, 0 or 1 by the sign of x |
| `int(x)`, `fix(x)` | whole number: `int` rounds down (−2.5 → −3), `fix` drops the fraction (−2.5 → −2) |

Workbench also has `sqrt` (the same as `sqr`), `atan` (the same as `atn`), and `asin` and
`acos` (in degrees); 4nec2 does not read these four. **Angles are in degrees** throughout,
as in 4nec2.

`pi` is built in. A deck that defines its own, `SY pi=3.14159`, uses its own value, as
4nec2 lets `SY` lines replace its predefined values; 4nec2 has no built-in `pi`, so a deck
for 4nec2 should define it.

A mistake is reported like any other bad expression, in Problems and in the table's
**Invalid Expression** warning, and the field is never sent to the engine: an unknown
function, a missing or extra value, a square root of a negative number, a log of zero or
less, `asin` or `acos` outside −1 to 1, `tan` of 90°, a power that is not a real number
such as `(-1)^0.5`, or any result too large, such as `10^1000`. 4nec2's `mod`,
`min` and `max` take two values, which Workbench does not support yet. Typing in a card
cell offers the functions, with their bracket, and `pi` alongside the variables.

Edits on a setup page stay pending, with the Apply button emphasized, until applied. `Enter`
applies them and `Esc` reverts them. Selecting something else applies valid pending
edits as one undoable step; only edits that cannot be applied ask whether to discard
them. Undo returns to the page an edit was made on.

**Deck** opens the NEC Deck in the center. **Validation** opens Problems in the bottom
panel; under it, the Average Gain Test and segmentation convergence each show their
result and a **Run** button. Click a study's row or its result to open it in the center.
**Run** starts the study without leaving the view you are in, and the row shows the
result when it finishes; convergence opens its view instead the first time for a model,
so its settings can be checked.

## Model

The model is edited in the **geometry editor** (2D and 3D geometry) in the center of the
main window, in the properties pane (forms and card tables) and variables, and in the
**NEC Deck** (raw source). **Model → NEC Deck**, or Deck in the model tree, shows the deck in
the center in place of the geometry; **← Geometry** or `Esc` returns. **Model → Geometry
Editor** brings the geometry back with the view focused.

### Geometry

The XY, XZ, YZ, and 3D views share selection with the card tables and the model tree.
When a model opens, the plane it spreads out most in takes the big 2D view (XZ for a
loop standing at y = 0, XY for a horizontal yagi). Double-click a small view's title, or
right-click it and choose **Make Main View**, to swap it in; the choice stays until another
model is opened. A view stays fitted as the window is resized until you zoom or pan it.
Ordinary `GW` wires can be selected and edited. The 2D views support endpoint and
whole-wire dragging, snapping, fitting, panning, and zooming. Right-click a wire
for properties, splitting, deletion, source creation, or AWG sizing.

Generated geometry—such as arcs, helices, transformations, and surface patches—is
displayed when supported but remains graphically read-only. Edit its originating
card in the **Other** table or in Raw Source.

Display units do not change model dimensions. Deck units and ordered `GS` scaling
remain separate from display and snap settings.

### Making Variables

A variable is an `SY` card, such as `SY len=5.1`; any card field can use it by name or in
an expression such as `len/2`. Each one written as a number gets a slider under
**Variables**, and the optimizer can search it. There are four ways to make one:

- **Type it into a cell.** In any card table, type `len`, `len/2` or `2*h + 0.1` over a
  number: a wire's segment count, coordinate or radius, a source voltage, a load's R or
  the segment it sits on, a line's Z0 or length, a network admittance, or a number in
  Other. If `len` is new, a box
  under the cell asks for its value, filled in, when it can be worked out, with the value
  that keeps the field as it is. Enter adds `SY len=…` after the other `SY` cards at the top
  of the deck; Esc changes nothing. As you type a name, the variables containing it are
  offered with their values (`len` offers `len`, `dlen` and `rlen`); choosing one replaces
  only the name being typed. In a tag, segment number or count the expression must come
  to a whole number, so `LD 0 1 mid mid 50` with `SY mid=6` loads segment 6, and
  `mid=5.5` is refused. Type codes and other fields chosen from a list take plain numbers
  only, and a wire's tag stays a plain number.
- **Right-click a field** in any card table and choose **Make
  Variable…**: create a new variable for its value, or pick an existing one. A field that
  already uses a variable offers **Change Variable…** and **Replace With Current Numeric
  Value**.
- **Add it in the Parameters table:** select **Variables** in the model tree and choose
  **Add Parameter**, then use its name in a field.
- **Write the `SY` card** in the NEC Deck.

The Parameters table lists every `SY` name with its expression; Resolved Value is the
evaluated number, not an inferred physical unit.

Parameter-controlled cells are marked and retain their source expressions. Type codes
and other fields chosen from a list take no variables, and a variable that sets a
whole-number field can only be swept in whole steps (see
[Segment Counts and Segment Numbers](#segment-counts-and-segment-numbers)). Parameterizing a
negative numeric field creates a positive parameter magnitude and preserves the field
sign in the reference. Linking an existing parameter similarly preserves an equal or
opposite current value, which supports symmetric geometry such as `-half_length` and
`half_length` without changing the model.

### Segment Counts and Segment Numbers

A wire's segment count and the segment a source, load, line or network uses can be
variables or expressions, like any other number:

```
SY segments=21, feed=(segments+1)/2
GW 1 segments 0 -5 0 0 5 0 .001
EX 0 1 feed 0 1 0
TL 1 feed 2 feed 50 0 0 0 0 0
```

`segments` and `feed` are names this deck defines, not NEC keywords; any valid name
works. The tables show the value (21, 11) with the expression in the cell's tooltip and
editor, and the solver gets the numbers. Change `segments` and everything that uses
`feed` follows it: the `EX` source and the `TL` end above stay on the same segment.

These fields are NEC integers, so an expression there must come to a whole number:

- Rounding error in the arithmetic is allowed: `(a+b)*10` with `a=0.1, b=0.2` is 3,
  although the computer gets 3.0000000000000004.
- A fractional value is an error at that field, and is never rounded: with
  `segments=20`, `feed` is 10.5 and Model Check reports `EX field 3, feed = 10.5, must be
  a whole number`. A count too large for a NEC integer, or an expression that does not
  give a finite number, is an error too. To round on purpose, use `int()` (rounds down)
  or `fix()` (drops the fraction), as in 4nec2: see
  [Expressions, Functions and pi](#expressions-functions-and-pi).
- NEC's special values keep their meaning: tag 0 with segments 0 on an `LD` loads every
  segment, and segment -1 on the first `TL` or `NT` of a group clears earlier ones,
  however they are written.
- A segment past the end of its wire is reported, not moved to the last segment.

The same checks apply to a deck opened from a file. It still opens with all of its
cards, so it can be corrected; it cannot be solved until the error is fixed.

To keep `feed` in the middle as `segments` changes, keep `segments` odd. In Optimize,
only a Parameter Sweep in whole steps can vary it: see
[Variables and Bounds](#variables-and-bounds).

### NEC Deck and Cards

The NEC Deck's raw source and the card tables operate on the same document.

- Use Raw Source for unrestricted deck editing and unsupported extensions.
- Use the card tables (Wires, Sources, Loads, Transmission lines, Networks, Other) for
  labels, choices, validation, and source mapping. The `EX` and `LD` type cells are lists
  such as "0 — Series RLC"; column headers carry units (R Ω, L H, C F, Z0 Ω, Y11 G S).
- Double-click an editable cell to change it; each cell edit is one undoable step. Fields
  written as symbols keep their text.
- Long numbers, such as those written by geometry drags or the optimizer, are shown
  at 6 significant figures to keep columns narrow. The deck keeps the exact value:
  hover a cell to see it, and editing starts from it.
- Type a name or an expression into a number cell of any table to use a variable; see
  [Making Variables](#making-variables). A cell written as an expression shows its value
  and **ƒx**; hover it to see the expression, and type over it to change it. Typing a
  number there replaces the expression. A new name asks for its value under the cell; an
  expression that cannot be worked out is refused with a message, and the deck is unchanged.
- Right-click a numeric cell and choose **Make Variable…** to give it a variable.
- Wire lengths in the Wires table are in the deck's unit (its
  `GS` scale); the unit is in each label, such as **X1 m**. The Geometry display unit only
  changes the 2D and 3D views, their grid and rulers.
- Selecting a row selects its source, load, line, or network everywhere, or moves the
  raw-source cursor to the card.

A `'` starts a 4nec2 comment anywhere on a card, as in `GW 1 21 0 0 0 0 0 5 .001 '
radiator`. NEC Workbench keeps it as written, reads the card's fields up to it, and
leaves it out of the deck it gives the solver; a line that is only a comment is not a
card. In `CM` and `CE` cards an apostrophe is ordinary text.

Unknown cards and formatting are preserved. Recognition does not imply that every
card has a dedicated editor or graphical representation; see
[NEC Card Support](nec-card-support.md).

For the exact backend profiles, card checks, severity rules, and current audit
boundaries, see the [NEC Validation Reference](nec-validation-reference.md).

### Undo, Redo and Revert to Saved

Source-backed model changes share one history. The toolbar's Undo and Redo say what they
would undo or redo. `Ctrl+Z`, and `Ctrl+Y` or `Ctrl+Shift+Z`, work anywhere in the main
window, including the variables' number boxes and the model tree; in a box with a value
typed but not applied, the first `Ctrl+Z` puts the value back. While typing in Raw Source
the editor keeps its own undo. Undo may reverse a change made in another workspace and may
navigate to that context. Solver runs, result selection, window layout, and historical
review are not model edits.

**File → Revert to Saved** (also on the toolbar) reloads the model's file after asking,
discarding every change since the last save. It is one undoable step, so Undo brings the
changes back. It is unavailable when nothing has changed or the model was never saved.

## Model Checking and Adequacy

**Check Model** parses source, resolves symbols, rebuilds semantic views, and
reports errors and warnings. Errors block analysis and optimization. Warnings
identify conditions requiring engineering judgment.

The **Validate** menu groups the static Model Check, Average Gain Test, and
segmentation convergence commands; running either study from the menu opens it in the
center. The static findings are listed in the bottom panel's **Problems** tab under a
note on what the check covers and the solver it checks against, one
row per finding with its severity, location (`L12` is deck line 12, `W3 · L12` also
names wire 3), and message; hover a message for its category. Double-click a finding
on a wire, source, load, transmission line, or network to select it, keeping the
geometry in view; any other finding opens the NEC Deck at its line.

Static checks include card ordering, geometry completeness, field types, references,
segment length, thin-wire ratios, source placement, adjoining segment consistency,
and large junctions. Static checks do not prove model accuracy.

Control-sequence checks follow the NEC-2 execution model rather than imposing one
fixed control-card order. Parameter cards must precede the execution request they
are intended to affect. After a multi-frequency request executes, repeat `FR`
before another execution group if that later request must traverse the full sweep.
During automatic frequency stepping, `NE` and `NH` require a following `XQ` or
`RP`. Workbench reports unused or ambiguous sequences but never silently reorders
the authored deck. See the [NEC-2 control-card documentation](https://www.nec2.org/part_3/control.html).

Leading `CM` comment cards must be terminated by `CE` before geometry begins. Every
complete deck must contain one final `EN` card; blank lines may follow it, but no
additional NEC cards may appear afterward.

### Automatic Segmentation

Automatic Segmentation previews proposed segment counts using the highest modeled
frequency and selected segments per wavelength. Applying the preview is one
undoable model edit, and it writes exactly the deck the preview describes. Supported
source, load, transmission-line and network references are remapped by relative
position; unsupported references block the operation. Decks that use one tag number
on more than one wire, or that refer to segments by absolute number (tag 0), are also
blocked for now, as is segmentation convergence testing.

Fields written with a variable or an expression are never overwritten, and `SY`
definitions are never changed. A wire is skipped, and keeps its segments, when its
`GW` segment count is symbolic, or when one of its `EX`, `LD`, `TL` or `NT` segment
references would have to move and that field is symbolic. For a `TL` or `NT` card each
end protects only its own wire, so the other wire can still change. The **Changes**
column says why each skipped wire was skipped, for example *Skipped: its segment count
is nseg on line 3*; to change such a wire, change the variable under **Variables**.

A source placed along its wire (see *Placing a Source on Its Wire*) follows its
position rather than being remapped: a 25% source on a wire going from 11 to 21
segments moves from segment 3 to segment 6, shown as *EX at 25%: 3 → 6*, and keeps its
mark. Its segment field never causes a skip, since the mark decides where it goes.

### Average Gain Test

Average Gain Test creates a temporary one-frequency, lossless deck in free space
or over perfect ground. It does not modify the authored model. Its result opens in the
center from its row in the model tree or **Validate → Average Gain Result**, and like
convergence studies, completed tests are also archived in the Runs tab.

### Segmentation Convergence

Convergence runs progressively refined versions of the same model and compares
successive impedance and available gain results. A source placed along its wire takes
its position on each refined wire; it cannot be placed along a tapered, arc or helix
wire in a convergence study yet. Tolerances describe numerical
stability between levels, not universal model correctness.

## Setup

Frequency, Ground, Requests, the reference impedance (Z0) and the feed system open in the
properties pane from their rows in the model tree, and Solver from **Configure…** in the engine list
beside Run; sources, loads, transmission lines, and networks are tables and forms in the
pane, opened from the model tree.

### Sources, Loads, Networks, and Environment

Each two-port network (`NT`) is given by its ports and its short-circuit admittances Y11,
Y12, and Y22 in siemens. **Add NT Card** writes a 50 Ω series connection between two
segments, since an `NT` port whose admittances are all zero carries no current and opens
the wire at that segment. New `TL` and `NT` cards are added next to the deck's existing
ones, since NEC-2 discards earlier networks and lines when other cards separate them.

References are validated against available wire tags and segments. Units shown in
the interface are converted to the NEC values stored in source.

#### Placing a Source on Its Wire

A voltage source (`EX` type 0 or 5) can sit on an exact segment, or at a position along
its wire that holds as the wire's segmentation changes:

- **Exact segment:** type a segment number, or a variable or expression such as `feed`,
  in the Sources table's Seg cell. This is how every source starts, and how existing
  decks stay. NEC Workbench never turns one into a position by itself.
- **Along wire:** type a percentage from End 1, such as `30%`, in the Seg cell, or
  right-click it and choose **Along Wire…**, which opens the cell on the percentage.
- **Center:** right-click the Seg cell and choose **Center of Wire (50%)**.

A source placed along its wire shows the segment it is on, styled like an expression,
with the percentage in its tooltip and editor. Right-click it and choose **Exact
Segment** to fix it on that segment, or type a segment number. The line under the table
says what was asked for and what it gives, for example `50% along wire 1 → segment 11
of 21, its middle 50% from End 1`; for an exact segment it reads `Segment 6 of 11, its
middle 50% from End 1`.

How the segment is chosen:

- The position is measured along the wire from End 1, by length, so arcs, helices and
  tapered segments are placed by where their segments really are.
- The source goes on the segment that contains that point. With equal segments this is
  also the segment whose middle is nearest. 0% gives the first segment and 100% the last.
- A point exactly on the joint between two segments goes to the one nearer End 1.
- With an even number of equal segments, no segment is centered: 50% falls on a joint, so
  10 segments give segment 5, whose middle is at 45%. The line under the table says so.
  Use an odd count to put the source in the middle.

The position is kept in the `EX` card as a 4nec2 comment, after the segment it gives:

```
EX 0 1 11 0 1 0 ' necwb:at=50%
```

`necwb:at` is a NEC Workbench extension. Each time the deck changes, NEC Workbench puts
the source on the segment at that point and writes the segment number in the field. A
variable, Undo, Auto Segmentation, the optimizer and convergence studies all move it.
The solver gets the number without the comment. 4nec2 and other programs read the
comment as a comment and use the segment written there; that number is updated with
any edit made in NEC Workbench, though not while you type in the NEC Deck. The comment is
kept through save and reopen and through Undo and Redo.

A position is refused, with the reason in Problems, for a tag carried by more than one
wire or tag 0 (NEC counts those segments across wires), a flat spiral (not drawn), and
`EX` types that do not sit on a segment.

When one segment carries more than one source, load, transmission-line end, or network
port, Workbench explains how NEC connects them. NEC-2 puts `EX` sources, `TL` ends, and
`NT` ports across the segment's gap, in parallel with one another, but an `LD` load sits
in series inside the segment. A load on a line end therefore acts in series with the
line, which is rarely what is meant; on a short stub wire it has almost no effect. When
the selected row of the Sources, Loads, Trans. lines or Networks table is affected, the
explanation shows in the line under the table. Hovering
the segment in a Geometry view shows the same text. Model Check warns about loads on a
line end or network port, and suggests the `TL` shunt admittance, an `NT` network, or a
short parallel wire to put the load across the port instead.

### Feed System

The **Feed** row in the model tree describes what lies between the antenna's feedpoint and
the radio, so the results can show what the radio sees. It opens a compact page: the source
and the one main line on top, and under them the **Network**, the whole feed system as one
list from the antenna to the radio.

- **Source**, for a deck with more than one source: which one the feed system feeds.
  **First source** feeds the lowest wire tag and segment.
- **Line**: None, a preset, or Custom, and its **Length** in feet or meters, following the
  geometry's display unit (feet for feet and inches). The presets, from their datasheets:
  RG-58 (Belden 8240), RG-8X (Belden 9258), RG-213 (Belden 8267), LMR-400 and LMR-240 (Times
  Microwave) and 450 Ω window line (ARRL Handbook, dry); hover one for its Z0, velocity
  factor and loss. **Custom** asks for Z0, the velocity factor and the matched loss in
  dB/100 ft at one frequency, which then grows as √f (conductor loss); tick **Second
  point** to give a loss at another frequency, which splits it between √f and f
  (dielectric loss). Choosing Custom after a preset starts from that preset's figures.
- **Network**: the balun and the matching parts, between **ANTENNA** and **RADIO**,
  described [below](#matching-network).

The line is worked out as a lossy line, its characteristic impedance complex at HF as
real coax is, so a mismatched line loses more than its matched loss. It is all calculated
after the solve: every change shows at once on the Smith chart, the SWR plots and the
results column, with no new run, and the results never go stale for it. The page writes
the deck when you leave a field, make a choice, or pause, as one Undo step. A value still
being typed counts as a change: Save is ready at once and saves it.

The feed system is saved in the deck as comment lines in its opening comment block, which
every NEC program reads past and no solver is given:

```
CM NECWB feed balun 4:1 at=radio loss=0.2dB
CM NECWB feed line custom z0=450 vf=0.91 length=66ft
CM NECWB feed loss 0.08dB/100ft@10MHz 0.27dB/100ft@100MHz
CM NECWB feed source 1 11
```

A deck with no comment block gets one, ending in `CE`. The results stay current, and
removing the feed system takes the block away again.

The lines can be edited in the NEC Deck as well; Model Check warns about one it cannot read,
about a source no `EX` card excites, which then feeds the first source, and about a part
along the line where the line cannot hold it. A line
Workbench cannot read, such as one a newer version wrote, is kept as it is and where it is
when the Feed page writes the deck; the page changes only the lines whose meaning it
changes, so a line you wrote your own way, or in another order, keeps its spelling and its
place until you change what it says. A new match part goes beside the parts next to it in
the network, so the order you wrote them in stays the order they apply. A feed item written
twice counts as its last line says, and that is the line an edit changes; a `loss` line for
a preset line, which has no effect, stays until the line becomes Custom. A value written
more finely than its field shows, such as a 4.37123:1 ratio, is kept exactly until you
change that field. Choosing None for the line and removing every part, the balun included,
removes them.

#### Matching Network

The **Network** list on the Feed page is the feed system as it is wired, from **ANTENNA** at
the top to **RADIO** at the bottom, in the order it is worked out. Each part sits at the
**Feedpoint end** (between the feedpoint and the line), **Along line** at a **Distance** from
the antenna, or the **Radio end** (between the line and the radio):

```
ANTENNA
L1   Series L 1.2 µH · Q 200 · Feedpoint
B2   Balun 4:1 · 0.2 dB · Feedpoint
     ┃ RG-213 10 ft · 0–10 ft
OS3  Open stub 2.4 ft RG-213 · at 10 ft
     ┃ RG-213 15 ft · 10–25 ft
C4   Shunt C 120 pF · at 25 ft
     ┃ RG-213 41 ft · 25–66 ft
T5   Transformer 2 : 1 · Radio
RADIO
```

Each part is labeled by its kind and its place in that order, as the Smith chart labels its
path: **L** inductor, **C** capacitor, **R** resistor, **T** transformer, **B** balun, **OS**
and **SS** open and shorted stub, **TL** series line. The gray **┃** rows are the main line,
cut into slices at the parts along it; they are worked out from the line and the parts and
cannot be edited themselves: selecting one selects the line, highlights all of it on the Smith
chart and puts the cursor in **Length**.

Every length and distance on the page, in the list and in the fields, is shown in the
app's length unit; the deck keeps each one as written, in its own unit. The mouse wheel
scrolls the page and changes a field only after you click into it.

A distance is measured from the antenna along the feed line only: a series line in the
network does not count. Under it the page shows how far the part is from the radio. The
distance is kept as you set it whatever the line's length: a part past the line's end is
worked out at the end, and with no line (or a line of length 0) every part along it is
worked out at the feedpoint end, after the feedpoint parts; its row turns red with ⚠, its
tooltip and the note under its distance say so, as Model Check does, and nothing is deleted
or rewritten. A part the deck gives a value it cannot have, such as a ratio of 0, a negative
capacitance or a stub with a Z0 of 0, stays in the list in red with ⚠ and its fields say why;
Model Check reports it, and the feed system is not worked out (no values at the radio) until
you change it. Parts at the same place apply in list order, the balun included: a stub just
before the balun and one just after it are different circuits.

- **+** adds a part after the selected one, at the same place (with nothing selected, last at
  the feedpoint end): **Series L**, **Shunt L**, **Series C**, **Shunt C**, **Series R**,
  **Shunt R**, a **Transformer** (an ideal one, ratio antenna side : radio side), a **Series
  line**, an **Open stub** or **Shorted stub** (a line in shunt), or the **Balun**. A feed
  system has one balun: while it has one, Balun is grayed out. **−** removes the selected
  part.
- **↑** moves the selected part toward the antenna and **↓** toward the radio. Among parts at
  the same place (the same end, or the same distance along the line) they swap it with its
  neighbor; that is the only way to change the order of parts at one place, the balun
  included, and the order is saved. A part already first (↑) or last (↓) at its place moves
  to the next place along: from **Radio** to the nearest distance along the line where a
  part already sits, and on to the next one, then **Feedpoint**, landing last at its new place
  going toward the antenna and first going toward the radio. With no line, Feedpoint and
  Radio are next to each other. To put a part anywhere else along the line, set its **At**.
  Each press is one Undo step. ↑ is grayed out only for the very first part, first at the
  feedpoint end, and ↓ only for the very last, last at the radio end.
- Below the list are the selected part's fields: **At**, its **Value** (µH, pF, Ω or the
  ratio) and, for an inductor or capacitor, its unloaded **Q** (a series loss resistance X/Q;
  **Ideal** for none, Q stays the same at every frequency). The balun's **Value** is its ratio,
  **antenna side : radio side** as impedances (a 4:1 balun turns a 200 Ω antenna into 50 Ω at
  the radio), and its **Loss** a fixed loss in dB, taken as a matched pad on its radio side,
  matched to the line's Z0 at the feedpoint end or along the line, and to the chart's Z0 at the
  radio end or with no line. A pad that sees a different impedance loses more than its rating,
  and not a little: a 6 dB pad matched to 50 Ω into 500 Ω takes 10.6 dB. A line or stub has a
  **Line** type and **Length**; a Custom one has **Z0**, **VF** and a **Loss** in dB/100 ft
  scaled as √f, 0 for a lossless line. A new stub starts 1 m (3 ft) long. At length 0 an open
  stub does nothing and a shorted one shorts the line: the radio then sees 0 Ω, and the strip
  shows its SWR as ∞. Changing **At** moves the part next to the line at its new end; along
  the line it keeps the distance it had, or starts at 0.
- The part selected on the page is drawn heavier on the Smith chart with its handles; a part
  clicked on the chart, or dragged there, is selected on the page. **Esc** in the list (or on
  the chart, with no drag under way) clears the selection on both.

On the [Smith chart](#smith-chart), with a feed system set, the chain's path at **At:** is
drawn part by part from the feedpoint impedance (marked **ANT**) to the radio's (**RADIO**),
each part with its label from the Feed page and a small arrowhead at its radio end. Each
family has its own color, the same on the chart, the network strip and the Feed page's
rows: the main line gray, a balun or transformer reddish purple, an inductor green, a
capacitor orange, a resistor vermillion (red-orange), a stub blue, and a series line gray and
dashed. They are bold, color-blind-friendly hues (from the Okabe-Ito set), and a dark theme
uses lighter shades of the same. The labels carry the meaning, so the colors are never the
only cue. Pointing at a part lights its path, its chip in the strip and its row on the Feed
page, and its tooltip names it and its direction ("Feed line RG-213, 0–10 ft from the antenna
(antenna → radio)", "SS2 Shorted stub RG-213 4 ft, at 10 ft (antenna → radio)"); pointing at
any slice of the main line lights them all. Pointing at a row on the Feed page or a chip in
the strip lights its path on the chart the same way. Pointing never selects anything and
never makes an Undo step. If ANT and RADIO fall on the same spot (a matched or very short
system), their labels go on opposite sides of it.

The first time a feed system's path is drawn, a small note at the bottom of the chart
explains it: "The path shows how your feed system moves the antenna's impedance to the
radio: ANT is the antenna, RADIO is what your radio sees. Select a part to drag it." Close
it with its ×; it is not shown again.

A small legend in a free corner of the chart, clear of the readout and the markers, tells
the curves apart: the whole sweep ("whole sweep at radio" or "at antenna"), the measured
file when one is shown, and the path ("feed system at 14.000 MHz", the **At:** frequency).
The readout keeps its own room beside or above the chart, whichever leaves the chart
larger, so it never covers a marker or a path, and a line too long for a narrow pane wraps.
Click a part's
path or label to select it (here and on the Feed page; clicking again where parts overlap
goes to the next one); a click selects and changes nothing. The selected part is drawn
heavier inside a white outline, and the readout adds a line for it: the impedance going in
on its antenna side, coming out on its radio side, and the power it loses
(`C3 · 45.6 − j71.6 Ω → 16.1 − j47.8 Ω · loss 0.00 dB`). Only the selected part shows its
handles, and the tooltip says which one is under the pointer:

- a **circle** at its radio-side end, for its value: a series part slides along its
  constant-resistance circle, a shunt part along its constant-conductance circle, a line or
  stub changes length (keeping the half-wave turns it has), a transformer its ratio;
- a **square** at its antenna-side end, for a part along the line: dragging it moves the part
  along the main line, following the line's real, lossy path from where the part is (it never
  jumps a half wavelength to another turn of the spiral). It stops at the next part along the
  line, or at either end of the line, so parts never pass each other; reorder them on the Feed
  page. Where the line is matched at the part, moving it hardly changes anything on the chart:
  the square is hollow, cannot be dragged, and the tooltip says to set the position on the
  Feed page.

Where the two handles sit on top of each other (an open stub of no length, for one), a press
takes the value and **Shift**+press the position, as the tooltip says. The drag starts only
once the pointer has moved a few pixels, so a click on a handle changes nothing. Clicks on
the trace's points, panning, the wheel, double-click Fit and the Measured menu work as
before.
The handle keeps the spot where you gripped it, and bringing the pointer back to where you
pressed puts the part back exactly as it was. The readout, the SWR plots, the strip
and the Feed page follow while you drag, with no new run, and releasing writes the deck as
one Undo step; a drag that ends with nothing changed writes nothing. **Esc** while
dragging puts the network back as it was, writes nothing, and leaves the deck saved or
unsaved as it was before the drag, an edit still waiting on the Feed page included; a drag
cut short, as when another window takes the focus, is canceled the same way. Saving during
a drag saves the deck without it, and the drag carries on. The drag aims for the pointer without counting Q or line loss, so with a low Q or a
lossy stub the handle lands slightly off it. A drag works from what it began with: a live
solve arriving during it does not move the part. What a drag writes is rounded: a distance or
a line's length to 0.01 ft (or 0.001 m, in the unit it is written in), a value to 4
significant digits, and the chart works with that rounded value too. A value typed on the
Feed page is kept exactly as typed. On the Feed page the arrows and the **↑**/**↓** keys
step a length or distance by 0.1 ft or 0.01 m, a part's value or Q by one in its
second-largest digit (100 pF by 10 pF, 4.7 µH by 0.1 µH), and a loss by 0.01 dB.

Under the chart, the **network strip** shows the feed system in one line, from the antenna to
the radio: `ANT → B1 4:1 → 10 ft → OS2 2.4 ft → 15 ft → C3 120 pF → 41 ft → RADIO`. Each
part is a chip with its color and label; the lengths between them are the main line's
slices. Point at a chip to light its path on the chart, and click it to select it, here, on
the chart and on the Feed page. That reaches parts whose paths sit on top of each other or
have no length to click, such as a stub of length 0. With a chip focused, **←** and **→**
select the part before or after it, and **Esc** clears the selection. A long network or a
narrow window scrolls the strip sideways (the wheel, or **‹** **›** at its ends), keeping the
selected chip in view; it never takes a second line. It follows every run, sweep, live
re-run, Feed page edit, Undo and Redo; before the first run it already lists the parts. The
**Parts** button in the chart's controls hides or shows it, remembered between sessions;
with no feed system there is neither strip nor button. **Export ▾ Image…** adds the same line as a
caption under the chart, cut short with … where it is wider than the image.

The network is saved as `CM NECWB match` lines, each place's parts in order from the
antenna toward the radio; a place is `feedpoint`, `radio`, or a distance such as `10ft` or
`3.2m`:

```
CM NECWB match feedpoint series-l 1.2uH q=200
CM NECWB match 10ft open-stub RG-213 length=2.4ft
CM NECWB match 25ft shunt-c 120pF
CM NECWB match radio short-stub custom z0=50 vf=0.66 loss=0.5dB/100ft@10MHz length=1.6m
```

The kinds are `series-l`, `shunt-l`, `series-c`, `shunt-c`, `series-r`, `shunt-r`,
`transformer`, `line`, `open-stub`, `short-stub` and `balun`; values take units (`pH` to
`H`, `pF` to `F`, `ohm` or `kohm`, a ratio such as `2.25:1`). The balun is written as a
`feed balun` line while it sits last at the feedpoint end or first at the radio end, as
every older deck has it, and otherwise as a match line among the others, such as
`CM NECWB match 10ft balun 4:1 loss=0.2dB` or a `match feedpoint balun` written ahead of
a feedpoint part. Older versions of Workbench cannot read a distance or a balun match line:
they report it and keep it as it is.

### Frequency

Edit the model's supported `FR` definition here. A sweep is represented by start,
spacing, and point count; the displayed final frequency is derived from those values.

The up and down arrows (and the mouse wheel) step **Start** and **End** by the sweep's
**Step**, so a 7.000–7.300 MHz sweep in 0.010 MHz steps moves Start to 7.010. For a
single frequency or a multiplicative sweep they step by the largest 1, 2 or 5 value at
most 1% of the frequency (0.05 MHz at 7.1 MHz, 0.1 MHz at 14.175 MHz, 1 MHz at 144 MHz).
**Step** moves through 0.001, 0.002, 0.005, 0.01, 0.02, 0.05 … MHz; a **Multiplier**
moves by 0.01 and stays above 1. Typing a value works as before.

**Quick Frequency Sweep** runs a temporary linear or logarithmic sweep without
rewriting the authored `FR` card. It is unavailable for a deck that changes the model
between solves (such as `FR`, `XQ`, `LD`, `FR`, `XQ`); its tooltip says so.

### Solver

Select the engine and, if you want one other than the one found, its executable. Each
engine remembers the path you chose; leave it empty to use the bundled nec2c or OpenNEC,
or the engine found on the PATH, shown grayed in the field. The engine selection controls
command-line or standard-input behavior; Workbench does not infer protocol from the
executable filename.

The **Run** menu opens the Run log and the Runs tab. **Run → Open Run Folder** opens
the folder of the run started in this session, or the newest stored run, in the system
file browser. The Run log is transient execution feedback; durable inputs, complete
raw output, notes, and read-only review remain in Run Review.

### Model Check

Choosing **Check Model** always opens Problems, including successful automatic
conversions such as `SY` expansion. Automatic checks after edits update Problems
silently unless they find errors; warnings are counted in the status bar.

### Requests

Manage `XQ` and supported normal-mode `RP` requests. Pattern presets populate a
known theta/phi grid; changing a populated field creates a visible draft that is
committed with **Apply Pattern Changes**. Deleting a pattern first dims and marks its
row; Apply commits the deletion, while Restore or discarding page edits keeps it.

| Preset | What it computes |
|---|---|
| Full 3D pattern | Every elevation and azimuth on a 5° grid. **Add Pattern** starts here. |
| Azimuth cut | A top view: every azimuth, 1° apart, at one elevation. Enter it in **At elevation**. |
| Elevation cut | A side view: every elevation, 1° apart, through one azimuth and the azimuth behind it. Enter it in **At azimuth**. |
| Custom RP grid | Any other theta/phi range, edited directly. |

When the model has ground, the presets stop at the horizon, since nothing radiates
below it. Next to **At elevation** the editor shows the NEC angle it writes: NEC θ is
measured down from straight up, so El 10° is θ 80°. The Theta and Phi fields below
always show the NEC values.

**Choosing the elevation for an azimuth cut.** In free space the main beam is usually
at the horizon (El 0°). Over ground it lifts off: the lowest lobe of a horizontal
antenna sits at about sin(El) ≈ λ / (4 × height), roughly 30° at ½ λ up, 14° at 1 λ
and 7° at 2 λ. You can't know the exact takeoff angle before running, so the usual
workflow is two steps:

1. Run the Full 3D pattern (or an elevation cut) and read its sampled peak, for
   example "12.960 dBi @ El 10°, Az 0° (5° grid)" in the results column.
2. Click **Add Cuts Through Peak**. It adds a 1° azimuth cut at the peak's elevation
   and a 1° elevation cut at the peak's azimuth, crossing at the peak. Run again for
   smooth, finely sampled cuts.

After a run, the Azimuth cut preset also starts at the last sampled peak's elevation.
Before any run it starts at El 10° over ground and El 0° in free space. Add Cuts
Through Peak waits until a pending pattern edit is applied or discarded, and skips a
cut that already exists.

Pattern frequencies may follow the model sweep, use one frequency, use an explicit
list, or use a custom continuous range. Explicit pattern frequencies do not replace
the model sweep used for impedance and currents. Workbench generates the necessary
temporary solver sequence and archives it as `model.nec`. A deck that changes the model
between solves runs as written, with its own `FR` and `RP` cards; the status bar and the
run's summary say the pattern frequencies were not applied.

Opening a model initializes this section from its `FR` card and selects **Use Model
FR Frequencies**. Changes remain in place while that model is open, including across
tab changes and model rechecks, but are reset from `FR` when another model is opened.
Use **Reset from Model FR** to restore this behavior without reopening the model.

For a single-frequency `FR` card, the increment may be omitted. Workbench treats it
as zero without reporting a finding and writes an explicit zero only in the generated
solver deck. Multi-frequency sweeps still require a positive increment.

Workbench also accepts original NEC free-format conventions, including comma field
separators, leading `+` signs, two-character card mnemonics followed immediately by
text, a leading UTF-8 byte-order mark, and an `FR` frequency count of zero as the
single-frequency default. Authored formatting is preserved when the source is not
explicitly edited.

Radiation calculations can dominate run time. Request only the angular and frequency
coverage needed for the intended result.

Optimization candidates retain their generated deck and solver artifacts. If a
candidate backend fails, its status and tooltip show the first solver message and
the complete merged solver output is saved as `solver.log` in that candidate's run
folder.

### Running

Run Analysis validates the current source, generates a numeric solver deck, creates
a unique run directory, and starts the solver asynchronously. The Run log shows the
command, output, elapsed time, and final status; **Copy Command**, **Open Run
Folder**, and **Stop** sit on its header line.

Stopping a run requests process termination. Partial output may remain for diagnosis,
but an interrupted run is not treated as a completed result.

## Results

Results remain associated with the exact archived solver deck that produced them.
If the active model changes, existing results are marked stale rather than silently
reinterpreted.

### Results Column

When a run finishes, the results column on the right of the main window updates; no
windows open. From top to bottom it shows:

- **At:** — the selected frequency. It is the only frequency selector: the key
  numbers, the thumbnails, the full view in the center, and the status bar all follow
  it. Double-click a point on a sweep plot or the Performance plot, click a point on
  the Smith chart, or click a row of the impedance table, to select that frequency
  there. A new run keeps the selected
  frequency when it has it; the first run of a model starts at its minimum SWR.
  Up, Right and the mouse wheel up move to the next higher frequency; Down, Left and
  wheel down to the next lower; both stop at the ends. Every list of solved frequencies
  steps this way, including Raw output, the pattern views and Run Review. In the
  pattern views Left and Right still step the cut angle unless the frequency list has
  focus.
- **Solve 2/2** — beside **At:**, only for a deck that solves the same frequency again
  after changing the model, such as `FR`, `XQ`, `LD`, `FR`, `XQ`. Each solve is one state
  of the model; its list names the cards read before it (**Solve 2 · after LD, EX**). Every
  view shows the chosen solve, so SWR across frequency never mixes two of them. A new run
  shows the last solve, the model as the deck ends, unless it has as many solves as the
  last run, which keeps the choice. Live values belong to the last solve and show only
  with it. The same solution printed twice (a later `FR` at a frequency already solved,
  with nothing changed) is one solve. Run Review has the same selector; the compared run and
  Segmentation Convergence use the last solve. Quick Frequency Sweep, the Average Gain
  Test, Optimize and Live need a deck that solves one configuration: they replace the
  deck's `FR` and `XQ` cards, which would merge its states into one it never solves, so
  they are unavailable and say why. The same goes for a deck whose `FR` card sits between
  two groups of `LD`, `EX` or `NT`/`TL` cards: the solver uses only the second group, and
  removing the `FR` would solve both. Run with explicit pattern frequencies runs such a
  deck as written.
- **R**, **X**, **SWR** with its Z0, **Gain** with its direction, **F/B**, and **F/R**
  at the selected frequency. With a [feed system](#feed-system) set, R, X and SWR are those
  at the end chosen by **Show at** on the Smith chart or SWR plots, and say so ("SWR at
  radio 1.08"); beside the SWR, in small text, is the other end's ("antenna 32.8") and, when
  it is 1 dB or more, the chain loss ("chain loss 15.50 dB"), so a low SWR bought with loss
  shows at a glance. The minimum SWR is searched over the same end. Then the band's minimum
  SWR and peak gain. Gain and F/B
  use the peak at the selected frequency as forward. F/R is the strongest sample more
  than 90° behind that peak at the same elevation; it reads **—** when the run has no
  azimuth samples behind the peak, and its tooltip says why. Click a number to open
  the view it comes from. **STALE** appears, and the numbers gray out, when the model
  has changed since the run.
- **Compare** and **Compare with run…** — another run drawn behind this one (see below).
- Four live thumbnails: SWR against frequency, the azimuth pattern, the elevation
  pattern, and the currents on the antenna. A thumbnail shrinks to a one-line note when
  the run has no data for it at the selected frequency. With no results yet, the
  column shows **Run analysis to see results** instead.
- **MORE VIEWS** — the impedance table, the Smith chart, currents along the wire, the
  currents table, the 3D pattern, and performance against frequency.

Click a thumbnail or a More Views entry to show that view, with all its controls, in
the center in place of the geometry. **← Geometry** or `Esc` returns to the geometry
editor with its tab and zoom unchanged. When the window is narrow, collapse a column
to give the center view more room.

### Summary and Numerical Results

Summary identifies model, run, backend, and reference impedance. Numerical views
show feedpoint impedance, SWR, current data, and available directional metrics by
frequency. Plot hover readouts expose exact sampled values.

After a completed analysis, Workbench automatically chooses the previous completed run
of the same saved model to compare with, but starts with it hidden. The results column has
one **Compare** checkbox, which draws that run dashed on the SWR and impedance plots, the
Smith chart, and the 2D, 3D, and performance views, and a **Compare with run…** menu to
choose another (the button then names it: **Compared with: …**). The line beneath says
whether the compared run is **Compatible**, **Partial**, or has **No matching data** for the
impedance and pattern data. A compared run is always one of your own runs; a file from an
analyzer is a [measurement](#measured-data), which has its own **Measured ▾** menu, so the
two are never confused. Manual choices
may come from another antenna; Workbench only draws genuinely matching frequencies,
feedpoints, and patterns. A pattern matches one at the same frequency over the same
directions, the one with the same RP number when there are several; the line beneath and
the 2D and 3D views use the same rule. Feedpoint values match by source (wire and segment)
and frequency, for the line beneath, the sweep plots and the Smith chart alike. Use
**Stop Comparing** in that menu to remove the selection.

### Smith Chart

**Smith chart** in More Views plots the feedpoint impedance of the shown solve across its
frequencies on an impedance Smith chart, normalized to the current Z0, which the title
names ("Smith · Z0 50 Ω") and which follows Setup's Z0 like the SWR plot. The grid has
circles of constant resistance and arcs of constant reactance, labeled in normalized
units (1.0 is Z0); the combo beside it draws a constant-SWR circle (1.5, 2 or 3, or
none), and Workbench remembers the choice.

- A square marks the start of the sweep and an arrowhead its end, each labeled with its
  frequency, so the direction of travel is clear. A solve of one frequency is a single
  marker.
- A ring marks the frequency selected in **At:**. Click a point of the trace to select its
  frequency everywhere.
- The corner readout shows the selected frequency, or the point under the pointer: the
  frequency, R + jX, |Γ| and its angle, SWR and return loss.
- With more than one feedpoint, each has its own trace and color and a legend names
  them; the picker beside the SWR circle shows one of them alone.
- A live point is a hollow marker over the last full run's trace, and the readout shows
  its values when it is at the selected frequency. The trace itself stays the full
  run's.
- A shown compared run is drawn dashed in the trace's color, and the readout adds
  its values at the selected frequency. A compared run of a single matching frequency is a
  hollow diamond.
- A negative resistance reflects more than it receives (|Γ| > 1), which is outside the
  chart: such a point is drawn on the rim with an open triangle pointing out, and a note
  under the chart counts them. Its SWR reads ∞ and its return loss is negative.

A wide sweep circles the chart once per resonance. The **range** combo (**All** at
first) shows less of it at once:

- It lists each amateur band (160 m to 2 m, IARU Region 2 / US edges) that holds at least
  one frequency of the shown solve; hover an entry for its edges. **Custom…** asks for a
  start and stop in MHz, and the range then gets an entry of its own.
- The range applies to every trace: the model, the compared run, live markers and
  the measured file. The start and end labels and the arrowhead follow it, and a band of one
  frequency is a single marker.
- When a value read out is outside the range, the readout still shows it, marked "outside
  range". Each line goes by its own frequency: the model's at **At:**, a measured file's at
  its own sample, so one can be in range while the other is not.
- Workbench remembers the range for each model until it closes. Another model starts at
  **All**. A remembered band that the current run doesn't reach shows as **All** until a
  run reaches it again.

To zoom, use the mouse wheel: the chart zooms around the pointer. Drag from an empty part
of the chart to pan; a click on a trace point still selects its frequency. **Fit** (or a
double-click) zooms to the traces with a small margin, never further out than the whole
chart. Pressed again when the chart is already fitted, it shows the whole chart. Picking
another range fits the chart to it. Grid labels that would overlap are left out, so the
ones shown stay readable at any zoom.

**Export ▾ → Image…** saves the chart as PNG or JPEG, as zoomed, as the last full run:
without live markers or their readout. **Export ▾ → CSV…** saves every feedpoint of the full run in the range,
with R, X, Z0, |Γ|, its angle, SWR and return loss. With a range other than **All**, the
status bar names it after either export.

#### Measured Data

A **measurement** is a one-port Touchstone file (`.s1p`) from a VNA or antenna analyzer, shown
over the model. There is one at a time, shared by the Smith chart, the SWR plot and the
impedance plot: load it from **Measured ▾ → Load…** on the Smith chart or the sweep plots
(the same menu on each), or from **File → Load Measurement…**. Loading another file replaces
it.

The option line may give the frequency in Hz, kHz, MHz or GHz, the values as RI, MA or DB,
and any reference `R`; lines starting with `!` are comments. Lines may end in LF, CR LF or CR
alone. A file of Y, Z, H or G parameters, a Touchstone 2 file, or a line Workbench cannot read
is refused, and the message says which line and why: that includes a negative MA magnitude
and a value too large to convert (a frequency, a dB magnitude or an angle).

- The measured S11 becomes an impedance using the file's own reference, then is drawn
  against the chart's Z0, so a 75 Ω file sits correctly on a 50 Ω chart.
- A sample whose impedance cannot be formed (Γ = 1, an ideal open, or one so close to it
  that the impedance overflows) is dropped. Every trace breaks there instead of joining
  across it, and **Info…** counts the dropped samples. A sample left alone between two
  dropped ones still shows, as a marker of its own.
- On the Smith chart it is a dash-dot trace of its own color across the whole file (or
  the chosen range), even outside the model's frequencies, named in the legend by its file
  name. A diamond marks the measured sample that stands for **At:**, and the readout adds its
  values and frequency; a file of one point is a single diamond. Clicking it selects nothing,
  since its frequencies are not the model's.
- The readout never pretends a sample is at **At:**. When the nearest sample is at another
  frequency it says how far, as **At:** minus the sample: "measured 14.195 MHz · Δ +5 kHz"
  at 14.200 MHz. When no sample stands for **At:** it says "no measurement at 14.200 MHz", with no marker and no values. A sample
  stands for **At:** when **At:** is inside the file's range and no farther from the sample
  than half the spacing between samples there (the smaller of the gaps to its two
  neighbors in the file, dropped samples included). In an evenly spaced sweep with nothing
  dropped that is everywhere in the file. A dropped sample is a hole: **At:** on it, or
  nearer it than a valid sample, has no measurement (14.0, an ideal open at 14.1 and 14.2:
  "no measurement at 14.100 MHz"). Where the sweep is sparse, the middle of the stretch has
  no measurement too. Values are
  never interpolated.
- The SWR plot draws its SWR, and the impedance plot its R and X, for the current Z0, in the
  same style, within the model's frequency range only, so a wide analyzer sweep never
  squashes the model's curve. The SWR plot's legend has one entry for it, with the file
  name; the impedance plot's has two, "irl.s1p R" (dash-dot, like the trace) and
  "irl.s1p X" (dotted). **Click any of them to hide or show the file**.
- **Measured ▾ → Show** (ticked) hides or shows it on every plot at once; the legend entries
  then read "(hidden)".
- **Measured ▾ → Info…** opens a small window, which you can leave open beside the plot,
  with the file's name and folder, its frequency range, how many samples it has and how many
  were dropped, its format and Z0, where it was measured, and whether it is shown as measured
  or moved through the feed system (and to which end). It follows the plot it was opened
  from, and closes when you leave that plot.
- **Measured ▾ → Remove** takes it away from every plot. Workbench remembers the file for a
  saved model and shows it again when the model opens; if the file has gone, it is
  forgotten with a note in the status bar. An unsaved model or an example keeps it until it
  closes, and saving the model remembers it.

With a [feed system](#feed-system) set, **Measured at the antenna (feedpoint)** / **Measured
at the radio (through the feed line)** in the **Measured ▾** menu says where the analyzer was
connected:

- **At the antenna** means the analyzer was connected straight to the feedpoint, so the file
  is the antenna alone.
- **At the radio** means it was connected where the radio goes, so the file includes the
  balun, feed line and any matching parts that were there when you measured.

Workbench remembers the choice with the file. Loading another file in place of one keeps the
choice; removing the file sets it back to the antenna, so the next file starts there, now and
after the model is reopened. The model and the file are always compared at the same plane:
with **Show at: Antenna**, a file measured at the radio is moved back through the feed system
to the feedpoint (de-embedded); with **Show at: Radio**, the model is moved forward to the
radio and a file measured at the feedpoint goes with it. Without a feed system, both are shown
as they are.

A file shown at the plane it was measured at is never moved, however the feed system is
changed. A file shown at the other plane is moved through the feed system **as it is now**:
Workbench does not keep the network the file was measured through. So a file measured at the
radio and shown at **Show at: Antenna** is labeled **estimate: backed out through the current
feed system**, in the legends, the Smith chart readout and the sweep plots' summary. When you
load the file, or change where it was measured, Workbench records the feed system as it is
then. If the feed system later differs, for example after you add or tune matching parts that
weren't there when you measured, the readout adds **feed system changed since this file was
loaded: the estimate includes parts that weren't there**; hover it to be reminded to compare
at **Show at: Radio**, where the file is exactly as measured. Nothing is blocked and nothing is
recalculated differently: it is a warning. To tell Workbench the file was measured through the
feed system as it is now, choose where it was measured again. The compared run is the old
antenna: at the feedpoint it is shown as solved, and at the radio it goes through the current
feed system too, so it compares antennas, not feed systems.

#### Show at: Antenna or Radio

With a [feed system](#feed-system) set, the Smith chart and the SWR plots get a **Show at**
combo. **Show at: Antenna** is the antenna's own impedance at its feedpoint; **Show at:
Radio** is what the radio sees after the feed system (balun, feed line and matching parts),
against the chart's Z0. Both views share the choice, and the SWR thumbnail and the results
column's R, X and SWR follow it. At the radio:

- The title says "at radio", and only the source the feed system feeds is drawn.
- The compared run goes through the current feed system too, so it compares the
  antennas rather than their feedlines.
- The readout adds **Chain loss** at the point read out (at either plane): the power from
  the radio over the power into the feedpoint, mismatch loss in the line included.
- **Export ▾ → CSV…** exports the values at the plane shown (at the radio, for the fed source only),
  with a `plane` column and the chain loss.

At either plane, the feed system's path at **At:** is drawn part by part; click a part to
select it and drag its handles; see [Matching Network](#matching-network).

#### Matching on the Smith chart

A walkthrough with a shipped example: N0KTB's 80–6 m off-center-fed dipole, hung in the
trees, sloping down, ends tied off at a wooden fence. It is fed through a 4:1 balun and
100 ft of RG-8X, and matched on 20 m with one stub along the coax. It takes about five minutes. The pictures were taken with OpenNEC 2.5.1;
nec2c gives the same numbers to the digits shown here.

1. **Open the example and run it.** **File → Open Example…**, choose
   `80-6 ocfd fence sloper.nec`, and press **Run** (`F5`). It sweeps 3.5 to 54 MHz in
   100 kHz steps.
2. **Pick the frequency.** In **At:** at the top of the results column choose **14.200
   MHz**. On its own, the antenna is about 367 − j372 Ω there: SWR 14.955 on 50 Ω coax.
3. **Look at the feed system.** Click **Feed** in the model tree. This example already has
   the real installation's feed system: **Line** RG-8X, **Length** 100 ft, and under
   **Network** the balun **B1**, 4:1 at the feedpoint. (For your own model, **+** → **Balun**
   adds one, starting at 4:1 with no loss.)
4. **Look at it from the radio.** In the results column, click **MORE VIEWS → Smith
   chart**. Set **Show at** to **Radio**, and the range to **20 m**. The path runs from
   **ANT** (the antenna) through **B1** and along the coax to **RADIO**. The results column
   reads **SWR at radio 2.718**, with the antenna's own SWR beside it in small text, and the
   chain loss is **2.01 dB**: with that mismatch on it, 100 ft of RG-8X loses a lot more
   than its matched loss.
5. **Add a stub along the line.** On the Feed page, with **B1** selected, click **+** and
   choose **Open stub**. Set its **At** to **Along line** and **Distance** to 16 ft. A new
   stub's **Line** starts as RG-213, whatever the main line is, so set it to **RG-8X**;
   leave its **Length** at 3 ft. The SWR at the radio drops to about 2.2.

   ![The Feed page: the 4:1 balun B1 at the feedpoint, 100 ft of RG-8X cut into slices of 16 ft and 84 ft by OS2, an open RG-8X stub 8.52 ft long at 16 ft from the antenna, with OS2's fields below](images/guide-feed-page.png)

6. **Drag it toward the center.** The stub, **OS2**, is selected on the chart too, drawn
   heavier with two handles. Drag the **circle** (its length) and watch the **RADIO** end of
   the path move toward the middle of the chart; the **square** moves it along the line.
   Keep an eye on **SWR at radio** in the results column and **Chain loss** in the readout.
   At 8.52 ft long, 16 ft from the antenna, the SWR at the radio is **1.025** and the
   chain loss falls to **1.44 dB**: matching near the antenna takes the mismatch off most of
   the coax. You can type values in the Feed page's fields instead; the ↑ and ↓ keys there
   step a length or distance by 0.1 ft.

   ![The Smith chart at Show at: Radio on 20 m: OS2 selected, its path from the end of the first 16 ft of coax curving to RADIO at the center, the tooltip "Drag: OS2 position along RG-8X" on its square handle, the readout showing SWR 1.03 and chain loss 1.44 dB at 14.200 MHz, and the parts strip ANT → B1 4:1 → 16 ft → OS2 8.52 ft → 84 ft → RADIO](images/guide-smith-drag.png)

7. **Try Esc and Undo.** Press **Esc** in the middle of a drag: the stub goes back where it
   was and nothing is written. After you let go, each drag is one step: **Undo**
   (`Ctrl+Z`) takes it back and **Redo** puts it back.
8. **Check the band.** Step **At:** through 20 m: the SWR at the radio is about 1.39 at
   14.000, 1.18 at 14.100 and 1.16 at 14.300 MHz. A stub match is a narrow one; set the range
   to **All** to see the rest of the sweep.
9. **Lock it in by saving.** **Save** (`Ctrl+S`) asks where to keep your copy, starting in
   `Documents/NEC Workbench`. The feed system and the stub are saved in the deck as
   `CM NECWB` comment lines, which other NEC programs read past.

#### Comparing with an analyzer measurement

The examples include N0KTB's measurement of this very antenna: `80-6 ocfd measured.s1p`,
taken with an analyzer at the radio end of the same 4:1 current balun and 100 ft of RG-8X.

1. **Match the measured setup.** The measurement has no stub, so select **OS2** on the Feed
   page and click **−** (or reopen the example).
2. **Load the file.** On the Smith chart click **Measured ▾ → Load…** (or **File → Load
   Measurement…**) and open `80-6 ocfd measured.s1p` from the examples: on Windows the
   `examples` folder beside `nec-workbench.exe`. On Linux the examples are inside the
   AppImage, so download the file from
   [GitHub](https://github.com/fizhoo/NEC-Workbench/raw/main/examples/80-6%20ocfd%20measured.s1p)
   instead.
3. **Say where it was measured.** **Measured ▾ → Measured at the radio (through the feed
   line)**. Your own files: choose **at the antenna** if the analyzer was connected
   straight to the feedpoint.
4. **Compare at the radio.** With **Show at: Radio**, the file is shown exactly as
   measured, and the model goes through the same balun and coax, so both are what the radio
   sees. At 14.200 MHz the readout's measured line says
   "measured 14.183 MHz · Δ +16.69 kHz": the nearest measured sample (Δ is **At:** minus the
   sample's frequency), never an interpolated one. Open the SWR plot (and the impedance
   plot) from the results column: the measurement is drawn there too, dash-dot, and clicking
   its legend entry hides or shows it.

   ![SWR and impedance at the radio from 3.5 to 54 MHz for the fence sloper: the model as a solid line with markers and N0KTB's measurement as a dash-dot line, the same dips in the same order, the measured ones a little lower in frequency](images/guide-measured-swr.png)

5. **What you see.** Model and measurement agree closely band by band: at 14.200 MHz the
   SWR at the radio is 2.72 in the model and 2.87 measured, at 18.100 MHz 1.40 and 1.57, at
   7.100 MHz 1.86 and 1.78. Each band's dip has about the same depth in both (1.55 and 1.56
   on 40 m, 1.15 and 1.08 on 17 m), but the real antenna's sit about 4–8% lower in frequency
   (40 m 7.30 → 6.97 MHz, 20 m 14.60 → 13.46 MHz, 15 m 22.0 → 20.3 MHz; less on 17 m and
   10 m): the wire's insulation, which slows the wave on it, isn't in the model. That is the
   kind of thing a measurement tells you to change in a model.
6. **The measurement is the antenna as it is.** Add the stub back and the model's trace
   moves to the center, but the measured one stays where it was: a file measured at the radio
   is shown exactly as measured, and Workbench does not move it through parts added after you
   measured. So the measured trace is your antenna today, without the stub (about SWR 2.9 at
   the radio at 14.200 MHz). Matching the measured antenna itself is planned for Alpha 8.
7. **What "estimate" means.** Switch to **Show at: Antenna**. The file is now moved back
   through the feed system to the feedpoint, and labeled **estimate: backed out through
   the current feed system**: Workbench can only use the balun and coax as you've described
   them, not the real ones. If you change the feed system after loading the file, such as
   adding a stub, the readout also warns that the feed system has changed since the file was
   loaded. **Show at: Radio** is where a file measured at the radio is exact.
8. **Measured ▾ → Info…** shows the file's range, samples, format and where it was
   measured.

### Currents

The full Currents view has three tabs. **Antenna** draws the segment currents on a 2D
view of the solved antenna; **Along Wire** plots magnitude along connected wire paths;
**Table** lists every segment.

On the Antenna tab, **Show** selects:

- **Magnitude** — a curve beside each wire whose distance from the wire shows how
  strong the current gets.
- **Phase** — wire color shows phase relative to the feed current on a circular
  scale, so −180° and +180° share a color. Segments carrying under 5% of the peak
  current are gray, because their phase is mostly numerical noise.
- **Instantaneous** — the actual current at one moment of the RF cycle. The side of
  the wire shows which way the current flows at that moment. Drag **Cycle** or press
  **Play** to watch it change; the magnitude envelope stays faintly visible. At 0° the
  feed current is at its positive peak.

**View** chooses the plane; Auto picks the one the antenna mostly lies in. Scroll to
zoom, drag to pan, and double-click to fit. **Scale** enlarges the curves, which are
otherwise sized so neighboring elements do not overlap. Hover a segment for its wire,
segment, current, and phase.

NEC reports current flowing from wire end 1 to end 2, so two parallel elements
entered in opposite directions appear 180° apart even when their physical currents
agree. The Antenna tab and the table's **Phase vs. feed** column therefore treat
straight wires as flowing toward +X, +Y, or +Z, and measure phase from the feed
current, so the feed segment reads 0° and other elements read as leading or lagging
it. The table's **NEC phase** column keeps the solver's own convention: current from end 1 to
end 2, measured against the source voltage. With several sources, the first source
NEC reports is the reference; with none, the column is labeled **Phase, common
direction** and only the direction rule applies. Curved wires keep NEC's direction.

Several wires may share a tag number; tag 0 is common in imported decks. The table's
**Segment** column counts within each wire, and **NEC segment** is the solver's own
number, counted through all wires, which tells such wires apart. The Antenna tab, Along
Wire, and the hover readout place every segment on its own wire. Model Check follows
NEC's rule for `EX`, `LD`, `TL`, and `NT` references: a segment number counts through
every wire with that tag in deck order, and tag 0 means an absolute segment number.

### Radiation

The radiation frequency selector includes only frequencies with pattern data.

- **2D Pattern** switches between elevation cuts (a side view at one azimuth) and
  azimuth cuts (a top view at one elevation) with **Show Azimuth Cut** / **Show
  Elevation Cut**, cycles available angles,
  reports peak and interpolated 3 dB beamwidth when computable, and probes nearby
  samples under the pointer. Each RP request is a separate **Pattern dataset**. The
  Show … Cut button moves to the cut that crosses the current one at its maximum. When
  the current dataset holds only one kind of cut, such as a 1° azimuth cut, it switches
  to the dataset whose crossing cut has the most samples, so the two cuts from **Add
  Cuts Through Peak** flip back and forth as a pair. The button's tooltip names the
  dataset it will use, or says why none qualifies, and after a switch the summary
  starts with "Switched to RP 3 …, crossing the previous cut's peak" until the next
  change. An azimuth cut needs at least three azimuths, so an elevation-cut dataset
  (just 0° and 180° at each elevation) offers no azimuth cuts of its own. **Go to
  Peak** moves the current cut to the dataset peak, keeping the kind of cut: an azimuth
  cut moves to the peak's elevation, an elevation cut to its azimuth. Every cut says
  which cut it is ("Elevation cut at Az 0°", "Azimuth cut at El 10°") and labels its
  strongest sample "Peak in this cut". When other RP data at the same frequency has a
  stronger sample, the summary adds "Sampled peak (all RP data) …, outside this cut". In Normalized mode the plot and the hover readout state the
  reference level, for example "0 dB = 7.410 dBi". Elevation cuts are labeled in
  elevation, with the horizon level and the cut's two azimuths marked at each side;
  when the pattern has nothing below the horizon (a model over ground) the plot is the
  upper semicircle. Azimuth cuts are seen from above, with Az 0° (+X) on the right and
  azimuth increasing counterclockwise toward +Y, as in EZNEC. A compatible compared run is drawn as a muted dashed
  trace from its matching pattern: the same frequency and the same directions.
  Workbench reports the compared run as unavailable rather than interpolating.
  Normalized mode normalizes each trace to its own peak for shape comparison;
  Absolute mode places both traces on the same dBi scale.
- **3D Pattern** renders the available theta/phi mesh as a lit surface colored by
  gain (dark blue at the floor to dark red at the peak), with antenna and current
  overlays. **Surface** chooses Shaded + grid, Shaded or Wireframe; **See-through**
  shows the antenna and the far side through a shaded surface. A solid surface hides
  the parts of the antenna inside or behind it; wire ends that stick out stay visible.
  Dragging turns the view about the middle of the pattern. The view fits the whole
  pattern below the legends until you drag, zoom or pan; **Reset View** returns to the
  starting angle and fits again. A dense pattern is drawn coarser while you drag. The
  controls wrap to fit a narrow center. A compatible historical grid appears as a muted
  dashed wireframe. It does not invent missing angular coverage.
- **Performance vs Frequency** shows available forward gain, F/B, and F/R metrics,
  with compatible historical curves shown dashed. The line above the plot reads
  "Gain toward El 15°, Az 45°: 5.900 dBi" for the selected frequency. Right-click a
  sample on the 2D or 3D pattern and choose **Use This Sample as Forward Direction** to
  set the forward elevation and azimuth from it.

Gains are shown as "6.670 dBi @ El 0°, Az 0°": elevation is measured above the horizon
(NEC θ = 90° − El) and azimuth is NEC φ. Tooltips give the NEC θ/φ, frequency, and
component, and a component other than Total is named ("dBi vertical").

Every peak is a calculated sample, so its precision depends on the RP step around it:

| RP step around the peak | Shown as | Meaning |
|---|---|---|
| 2° or finer | `12.960 dBi @ El 10°, Az 0°` | Close to the true peak. |
| over 2°, up to 5° | `… @ El 10°, Az 0° (5° grid)` | Good for locating the lobe; the true peak may be a degree or two away and a few tenths of a dB higher. |
| over 5° | `… (sampled, RP step 10°)` | The true peak may sit well between samples; request a finer RP. |

Azimuth steps are judged by their true spacing, which shrinks toward the zenith: a 10°
azimuth step at El 80° is only about 1.7° apart, so a high-angle peak is not flagged
for it. The note still quotes the RP step as entered.

**Add Cuts Through Peak** (on the Requests page) adds 1° cuts through the peak. After
the next run the finer sample wins and the note disappears.

**Which peak is which?** Each label says how much of the pattern it searched:

| Label | Where | Searches |
|---|---|---|
| Peak in this cut | 2D Pattern | the cut on screen |
| Dataset peak | 3D Pattern; **Go to Peak** | the selected RP dataset |
| Sampled peak (all RP data) | 2D Pattern note; **Use Sampled Peak** | every RP dataset at the selected frequency |
| Peak at this frequency | Results column | every RP dataset at the selected frequency |
| Peak across the band | Results column | every frequency |
| Sampled peak (5° grid) | Optimizer **Find Sampled Peak** | a temporary 5° grid at one frequency |

F/B compares the peak with the same elevation angle turned 180° in azimuth, as other
amateur modeling programs do, so an elevated beam over ground still has an F/B. If the
pattern does not contain that sample, F/B is unavailable rather than substituted with
minimum gain. F/R compares the front with the strongest sample at the same elevation and
more than 90° away in azimuth; it is not a full rear-hemisphere search.

### Runs and Historical Review

The **Runs** tab lists the durable run directories. **Review**, or double-clicking a
row, opens one reusable read-only Run Review window. Neither replaces the active
editor.

Use **Compare with Run** to choose a completed analysis or quick sweep to compare with.
Then turn on **Compare** in the results column. The compared run remains labeled and never
becomes the active result or model.

The results column compares one run at a time. Comparing several
runs belongs in a separate comparison workflow and is not performed implicitly.

Use **Note…**, or double-click the Note cell, to record what changed or why
a run matters. Notes are stored only in run metadata; they do not alter archived NEC
input or solver output. A compared run's label uses the note when one is available.

Run Review can display the authored source and generated solver deck. Use **Open
as New Model** only when you intentionally want an archived deck in the editor.

Optimization candidates and validation steps are grouped under their parent session
instead of appearing as unrelated ordinary runs.

### Run Artifacts

A normal run directory contains at least:

- `model.source.nec` — authored source
- `model.nec` — generated numeric solver input
- `model.out` — solver output
- `run.log` and JSON metadata

These files provide reproducibility and should not be confused with the currently
open model.

## Optimize

**Optimize** on the toolbar or in the Run menu opens the optimizer in a window of its
own, or brings it to the front. The first time it opens at about 80% of the main window's
size, on another monitor if there is one, else beside the main window or over its
right-hand side, so the geometry stays in view where the screen allows; after that it
reopens where you left it. Either window comes to the front when clicked, and closing the
main window closes the optimizer. The setup and the results sit side by side; in a narrow
window the setup stacks above the results and the window scrolls vertically. Save, Undo
and Redo work from it too.

Closing the optimizer only hides it: it keeps its variables, objective, method,
candidates and progress, and a running optimization continues, with the toolbar button
reading **Optimizing…** until it finishes. Editing the model keeps the candidates too;
opening or starting another model stops a running optimization and clears them.

A study runs on the model as it was when it started. Applying a candidate after the
model changed asks first, listing the variables and card fields that differ; the
optimized variables' own values do not count as a change.

Optimization consumes existing parameters. It does not decide which NEC fields a
parameter controls. When another field needs one, **Make Variable…** brings the main
window forward with the wire table open: right-click a cell and choose **Make
Variable…**.

### Search Methods

- **Parameter Sweep** evaluates evenly spaced values for one parameter. Use it to
  inspect the full response across a known range.
- **Adaptive Optimize** performs bounded coordinate refinements around the current
  best result. It is transparent and efficient for localized improvement.
- **Nelder–Mead** moves a bounded simplex and can adjust interacting continuous
  parameters together.
- **Differential Evolution** uses a seeded bounded population to explore broader,
  multi-modal search spaces.

All methods use the same variables, frequency plan, objective, candidate evaluator,
artifacts, cancellation, and Apply actions. They differ only in candidate proposal
and stopping rules.

### Variables and Bounds

Choose the search **Method** at the top of the Search section, then check the
parameters to search and set **Min**, **Max**, and **Tol.** (parameter tolerance) in
the same table for every method. The table shows up to eight parameters before it
scrolls. Bounds constrain proposed candidates. Parameter tolerance describes
spatial convergence; score tolerance describes objective improvement. They are
different quantities.

Parameter Sweep varies exactly one parameter: checking a row in Sweep mode replaces
the previous choice. The other methods change every checked parameter together.

A variable that sets a whole-number field, such as a segment count, or a segment
through another variable, is not checked to start with. Its **Use** tooltip names the
field. Adaptive Optimize, Nelder–Mead and Differential Evolution try fractional values,
so they refuse it. A Parameter Sweep can vary it if every value it tries keeps those
fields whole: Min 5, Max 21 and 9 evaluations try 5, 7, … 21, the odd counts that keep
a centered feed. 8 evaluations would try 7.29 and are refused. A variable that only
reaches decimal fields, such as a length, is unaffected, even when other expressions
use it.

When the run button is unavailable, the status line under the progress bar states
the first thing that must be fixed. An incomplete objective, such as a directional
goal whose direction has not been set up, is also flagged in red under the Objective
summary.

### Frequencies

Every candidate uses the selected frequency plan:

- the model `FR` sweep
- an explicit editable list
- a custom continuous sweep
- amateur-band convenience values

Explicit lists can cover separated bands without calculating every frequency between
them. The workload summary shows the number of candidate-frequency calculations.

### Objectives

Available criteria include SWR, resistance, reactance, forward gain, F/B, and F/R.
A zero weight disables a criterion. Each enabled criterion selects:

- **Goal** — Minimize, Maximize, Target, Good Enough ≤, or Good Enough ≥
- **Value** — used by Target or Good Enough
- **Band Evaluation** — worst point, average, or best point across the frequency plan
- **Weight** — relative influence on the combined score

The Objective Summary translates the configured rows into plain-language bullets.
Lower combined scores are always better. Contributions are normalized before
weighting so ohms and decibels are not combined as raw, incompatible numbers.

Use **Minimize Worst-Case SWR** when every reduction in the highest SWR should
improve the score. Use **Keep SWR Below Limit** when meeting the limit is sufficient;
all candidates at or below that limit receive zero SWR penalty, allowing other
enabled criteria to decide among them.

Examples:

- Minimize SWR with Worst Point protects the highest SWR in the plan.
- Maximize gain with Worst Point protects the lowest gain in the plan.
- Good Enough SWR ≤ 2 contributes no penalty where the threshold is satisfied.

Directional objectives select a radiation component and one 2D pattern slice:

- **Azimuth** measures around the antenna at a selected elevation.
- **Elevation** measures above the ground at a selected azimuth.
- **Strongest gain in this slice** is the default and follows the strongest
  sampled lobe for every candidate and frequency.
- **Gain at a specific angle** evaluates one direction and prevents the
  optimizer from switching between lobes.

Use **Choose…** beside **Directional setup** to open the temporary direction
dialog. It shows one selected pattern preview without adding another permanent
panel to the optimization workspace. If a prior multi-angle pattern is
available, Workbench initially fills the slice from its maximum-gain direction.

Tracked cuts use 5-degree samples. They can follow a lobe as geometry changes, but
are more expensive than a specified direction and may switch between competing
lobes. Candidate frequency details show the elevation and azimuth actually selected
(NEC θ/φ in the cell tooltip). F/B
compares the front with the same elevation turned 180° in azimuth; F/R uses the
strongest sample at the lobe's elevation more than 90° away in azimuth, the same rule
as the results column and the pattern views. An elevation cut has no azimuth spread, so there F/R uses the
back half of the cut. **F/R rear region** can switch to **F/R (3D rear hemisphere)**,
which takes the strongest sample more than 90° from the front at any elevation and adds
a 5° grid to every candidate run so those samples exist. [Radiation](#radiation) defines
forward gain, F/B and F/R as the results column measures them.

**Find Sampled Peak (5° grid)…** runs a temporary one-frequency, 5-degree radiation grid
at the first optimization frequency and uses its sampled peak to seed the default slice.
The true peak may lie between grid points; tracked cuts still find the strongest
sample in every candidate.
It does not start optimization or modify the authored NEC model. Over ground it
searches the upper hemisphere; in free space it searches the full sphere. The
button changes to **Update Sampled Peak…** after a usable result and reports when that
direction becomes stale after a model change.

An ordinary active-model run with a multi-angle radiation pattern can provide the
same seed. **Use Latest Sampled Peak** then copies the peak direction from the
latest active-model pattern nearest the first optimization frequency.
When a valid latest pattern exists, enabling a tracked directional objective or
selecting a tracked strategy automatically seeds the cut from that pattern's peak.
**Use Latest Peak to Set Cut** manually reseeds it. A prior run is therefore useful
for setup, but tracked-cut modes recalculate the strongest direction for every
candidate rather than locking to that initial peak. NEC theta is measured down from
the +Z axis, so theta 90 degrees is the horizon and may be a pattern null over ground.

### Starting Model and Candidate Results

Optimization starts from a solver result for the actual current model. This is the
**starting model** shown in Candidate Results and is called the optimization
baseline internally. If no
compatible result is available, the run button reads **Build Baseline & Optimize**.
Workbench first runs only the study frequencies and focused outputs required by the
enabled objective, then starts the selected search after that baseline succeeds.
This internal optimization run leaves the results column unchanged and keeps Optimize in
front. Use **Run Analysis**—or **Apply This Candidate and Run**—to run the authored
deck requests and update the results column.

A baseline is compatible only when its solver-effective model, backend, reference
impedance, required frequencies, and radiation coverage match the study. Directional
objectives require the same theta/phi cut grid used by their candidates; a broader
but different authored pattern is not silently substituted. Comment, formatting,
and temporary request changes do not by themselves stale the model fingerprint. The
baseline status explains when another run is required.

The candidate table and objective plot retain the evaluated values and score
breakdown. The winning row is selected and centered when a study completes.
Double-click a candidate to open **Candidate Results**. Candidate-only
SWR/impedance plots are shown first. The Results view also contains the 2D pattern,
**Directional vs Frequency** for Gain/F/B/F/R when available, and Objective Details;
the numeric frequency table remains beside Results. This is temporary optimization
data, not the active model's live results.

Enable **Compare with starting model** only when a comparison is wanted. Candidate
traces remain solid and starting-model traces are dashed on SWR/impedance, 2D pattern,
and Directional vs Frequency views; Objective Details then adds
candidate-minus-starting-model deltas for enabled criteria. This compares one
candidate with the model recorded before the search, not multiple candidates. The
results column remains reserved for normal analysis runs and the run chosen with
**Compare with run…**.

The candidate menu can apply a scored candidate directly to the model or apply it
and start a normal analysis. The existing **Apply Best to Model** action remains the
shortcut for the winning row. After evaluation stops, click any numeric column heading from
Value through F/R to sort the table; Status and Run remain informational. Gain,
F/B, and F/R initially sort highest-first, while the other numeric columns sort
lowest-first. Row tooltips retain the full objective score to six decimal places
when several displayed three-decimal scores appear tied.

If a required directional result is missing, the candidate remains unscored and
the status identifies the affected frequency and direction. Valid impedance
measurements remain available for inspection. Workbench distinguishes absent
pattern coverage from a solver-reported pattern null (`-999.99 dBi`).

Candidate measurements remain optimization data until explicitly promoted:

- **Apply Best to Model** writes the winning values into active `SY` definitions.
- **Apply This Candidate to Model** applies a manually selected candidate.
- **Apply This Candidate and Run** applies it and starts a normal analysis.

Apply is one undoable source edit and leaves the optimizer in front; Undo brings it
back. It does not alter archived candidate artifacts.

### Choosing a Method

- Start with Parameter Sweep for one variable or to understand a range.
- Use Nelder–Mead for a small, smooth, interacting parameter set.
- Use Differential Evolution when local minima are likely or the initial region is uncertain.
- Use Adaptive Optimize when you want a simple, inspectable coarse-to-fine search.

Always inspect the winning model, candidate curves, bounds, validation findings,
and solver output. An optimizer finds a better score under the stated model and
objective; it does not establish physical validity or construction tolerance.

## Parameterized Source Example

```text
SY frequency=7.1, halfLength=10.03
SY segments=41, feedSegment=(segments+1)/2
GW 1 segments -halfLength 0 10 halfLength 0 10 0.001
FR 0 1 0 0 frequency 0
```

Names are case-insensitive and must be declared before use. Expressions support
parentheses, `+`, `-`, `*`, `/` and `^`, 4nec2's functions such as `sqr`, `sin` and `log10`
(angles in degrees), and `pi` (see Expressions, Functions and pi under Variables). Check
Model reports expression errors on their source lines. See `examples/40m-symbolic-dipole.nec` for a complete model.

## Practical Guidance

- Save the authored model before major edits or long studies.
- Treat warnings as review prompts, not automatic pass/fail judgments.
- Keep pattern requests no larger than needed.
- Confirm that optimization bounds are physically meaningful.
- Re-run the applied finalist as an ordinary analysis.
- Use AGT and segmentation convergence before trusting small performance differences.
