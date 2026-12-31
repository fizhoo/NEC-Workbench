# Development Roadmap

This document records direction rather than promised release dates. NEC
Workbench stays solver-independent: it ships nec2c so that it works out of the box,
runs every engine as a separate program, and can use others the user installs.

## Current Baseline

### Modeling

- One source-backed document shared by Raw Source, the card tables, geometry,
  model setup, parameter editing, validation, and Undo/Redo
- One main window: the geometry editor, NEC Deck, full result views and the validation
  studies take turns in the center, with a slider for each `SY` variable under the model
  tree; the optimizer has a window of its own
- The card tables show long numbers at 6 significant figures while the
  deck keeps full precision
- Editable straight-wire geometry plus read-only display of supported generated
  wires, transformations, and surface patches
- Structured frequency, source, environment, load, transmission-line, request,
  `SY`, and reference-impedance workflows
- Complete NEC-2 mnemonic recognition with unknown extensions preserved

### Analysis and Results

- Toolbar, and a model tree with per-item rows, model-quality studies, and a properties
  pane that hosts the setup and wire editors
- Results column with one selected frequency, key numbers (including F/R), live
  thumbnails, and full result views in the center of the main window
- Bundled `nec2c` 1.3.3 in both packages, plus OpenNEC, 4nec2 NEC2dXS, and the user's own
  `nec2c` with independent saved paths; the shipped examples open from File → Open Example… as untitled copies
- Normal runs and temporary quick sweeps without rewriting the authored model
- Durable run history with authored source, generated solver deck, output, logs,
  metadata, editable run notes, read-only historical Run Review, and Open Run Folder
- Impedance/SWR and 2D/3D radiation inspection, and a Smith chart of the
  impedance at the antenna or the radio with the selected frequency, live points and the
  compared run
- A measured `.s1p` file over the model: whole on the Smith chart, as SWR and R/X on the
  SWR and impedance plots within the model's frequencies, with one shared Measured ▾ menu
  and an Info… window, remembered for each saved model
- A feed system between the feedpoint and the radio (a balun or unun at either end of the
  line, and a lossy line from presets or datasheet figures), saved in the deck as
  `CM NECWB` lines and worked out after the solve; the Smith chart and SWR plots show
  either plane, the results column the SWR at the radio, and a measured file is compared
  at the same plane, moved through the feed system from where it was measured
- A matching network in the feed system (series and shunt L and C with Q, resistors, a
  transformer, series lines and open or short stubs, at the feedpoint end, the radio end
  or anywhere along the line), each part's path drawn and labeled on the Smith chart at
  the selected frequency, its value and position draggable there, live without a new
  solve, with a parts strip under the chart
- Currents on a 2D view of the antenna as magnitude, feed-relative phase, or an
  animated RF cycle, with a common straight-wire direction, along-wire plots, and a
  segment table; the 2D and 3D geometry views and the 3D pattern color the wires by
  current
- One labeled compared run (Compare with run…) shown independently in compatible
  impedance/SWR, Smith chart and radiation views
- Static adequacy checks, Average Gain Test, and segmentation convergence

### Optimization

- Source-backed `SY` parameters and structured-card parameter promotion
- Single-variable exhaustive sweep
- Multi-variable adaptive coordinate search, Nelder–Mead, and seeded Differential Evolution
- Shared frequency plans and weighted SWR, resistance, reactance, gain, F/B, and F/R objectives
- Per-criterion goal and band reduction, retained candidate details, and explicit
  undoable application of a selected result
- Automatic compatible baseline runs with a candidate review window comparing
  impedance, SWR, and available 2D radiation patterns
- Unified search setup that states why a run cannot start, and cached pattern
  results so switching objective presets is immediate

### Delivery

- Automated Linux AppImage and Windows ZIP builds (Windows without a console window)
- Optimized `RelWithDebInfo` default build type
- Automated core, plot, and optimization test suites; core logic remains Qt-free
- In-application tooltips for detailed control behavior

## Current Milestone

`v0.1.0-alpha.1` established the first public Linux AppImage and Windows ZIP baseline.
`v0.1.0-alpha.2` delivered run references and notes, the currents-on-antenna view, and a
faster optimizer.

`v0.1.0-alpha.3` replaces Alpha 2's Home control panel and separate work and result
windows with one main window: the model tree, variables and properties pane on the
left; the geometry, NEC Deck, full result views and the validation studies in the
center; the results column on the right; and the bottom panel for Problems, the Run
log, Runs and Raw output. The optimizer, its candidate review and historical Run Review
are separate windows. It also ships nec2c and the examples, so it works out of the box.

`v0.1.0-alpha.4` bundles OpenNEC 2.5.0 b3 beside nec2c, which stays the default, ships the
user guide in the packages, and follows up on the single-window rework with smaller fixes.

`v0.1.0-alpha.5` moves the bundled OpenNEC to the final 2.5.0 release, refreshes the
examples and makes frequency stepping go up on Up and wheel-up in every frequency picker.

`v0.1.0-alpha.6` puts File → Open Example… in the menu, opening the shipped examples as
untitled copies, and adds 4nec2's math functions and a built-in `pi` to `SY` expressions.

`v0.1.0-alpha.7` adds the Smith chart with a band filter and zoom, measured `.s1p` files on
the Smith chart and the SWR and impedance plots, and a feed system between the feedpoint
and the radio (balun, lossy feed line and matching parts placed anywhere along it), shown
at the antenna or the radio and dragged on the Smith chart to match. It bundles OpenNEC
2.5.1 and ships a real measurement of an 80–6 m OCF dipole as an example.

Next steps:

- Alpha 8: matching the real measured antenna, starting from its `.s1p` rather than the model
- Automatic L, Pi and T network and stub matching for a chosen frequency
- A network optimizer that tunes the matching parts across several bands
- Optionally, exporting the feed system and matching network as NEC `TL`/`NT` cards (a
  lossless approximation) for other NEC programs
- An engine adapter layer, so each engine's command, input, capabilities and model
  checks live in one place and further engines plug in without touching the rest
- A parallel optimizer that solves several candidates at once
- Field-test the single-window workflow across solver backends and platforms, and keep
  regression coverage and card-support claims in step with the code

The first imported-deck validation audit is complete and documented in the
[NEC Validation Reference](nec-validation-reference.md). Follow-up work should focus
on verified extension profiles and confirmed corpus regressions rather than broad,
solver-specific permissiveness.

The Linux broad-deck pass now covers all 113 OpenNEC example decks through Workbench
validation plus available NEC2C and OpenNEC execution. Workbench blocked every deck
that failed NEC2C and parsed every finite result report. Focused sequencing probes
also confirm the combined OpenNEC fixes; remaining OpenNEC multiple-source behavior
is documented as a backend issue.

## Near-Term Work

### Optimization Confidence

- Finalist sensitivity and construction-tolerance analysis
- Revisit a compact, non-blocking warning when a parameter's current value falls
  outside its optimization bounds; avoid adding a persistent action bar
- Optional per-frequency or per-band importance and explicit pass/fail constraints
- Two-variable grid sweeps and objective heat maps
- Refine the one-candidate/one-baseline comparison from field testing; broader
  multi-candidate overlays remain deferred unless they demonstrate clear value
- Continue validating objective calculations and search stopping reasons with tests
- Objectives at the radio plane: SWR and impedance through the deck's feed system

Additional search algorithms should be added only when they offer a clear advantage
over the existing reproducible methods.

### Results and Validation

- CSV export for numerical result tables
- Refine one-run historical overlays from cross-platform field testing before considering
  a separate multi-run comparison workflow
- Convergence plots for impedance, gain, and pattern changes
- Input-power normalization for current and field amplitudes
- Currents follow-ups: phase along each wire in Along Wire, and a selectable phase
  reference for multi-source arrays
- Near-field parsing and visualization

### Modeling

- Flat-spiral `GH` semantic geometry
- 4nec2's two-value `SY` functions `mod`, `min` and `max`, which need commas inside
  brackets to be kept out of the `SY` and card-field separators
- Additional card-specific editors where labels and constraints improve safety
- Broader attachment remapping, including supported `NT` cases
- Antenna templates and a guided antenna creator

## Longer Term

- Standalone transmission-line, stub, and phasing calculators
- Additional polarization views
- Signed installers and broader platform packaging
- Accessibility and theme refinement
- Carefully bounded plugin interfaces after core model, solver, and result APIs stabilize

See [NEC Card Support](nec-card-support.md) for current card-level behavior. Ideas
that are not yet scheduled remain in [Scratchpad](scratchpad.md).
