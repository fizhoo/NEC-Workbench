# Feed-chain order: positioned parts on one physical feedline

Status: approved design (2026-12-19), written down with PR A (2026-12-23); PR B's specifics
in §15, PR C's in §16, PR D's in §17, the alpha.7 polish in §18, the shared measurement and
↑/↓ across places in §19.
This file is the reference for PR A to PR D. Start from it after a context reset: it records
what was decided, what is built, and what is still to build. Where the code and this file
disagree, the file says what was agreed; fix whichever one is wrong, and say so in the PR.

| PR | Scope | State |
|---|---|---|
| PR 0 (#40) | Drag threshold, Esc cancel, no Undo step when nothing changed, unreadable feed lines kept, exact values kept, overlay regression tests | merged (44852f3) |
| PR A (#41) | Physical model, grammar, electrical sequence, RF tests, minimal Feed-page support for positions | merged (bba4459) |
| PR B (#42) | Physical Feed page list, family labels in electrical order, Feed page → chart selection | merged (84191d1) |
| PR C (#43) | Selection-first chart interaction and position dragging | merged (2e1da7e) |
| PR D (#44) | Family colours, labels, ANT/RADIO markers, arrows, network strip | merged (c38dfe4) |
| Polish (#47) | First-user fixes before alpha.7: strip after a run, spin boxes, Show at, summary, legend, tooltips, hover, colours (§18) | merged (be99d72) |
| Measured | Last before alpha.7: one shared measurement on every frequency plot, Info…, estimate label, readout Δf, dropped samples, ↑/↓ across places, caption placement, "Compare with run…" (§19) | open, not merged |
| alpha.8 | Measured-antenna matching: a frozen measured-through network, "Match against: Measured" (§19.8) | not started |
| Later | Contextual g = 1 circle; lossy inverse value tuning | not started |

Each PR is authorised separately. Do only the authorised one, open it into main, do not
merge, and stop for review.

## 1. Terms

- **Main line**: the one physical feedline from the antenna to the radio (`FeedChain::line`).
  There is at most one.
- **Part**: anything placed on the feed system other than the main line: the balun, an ideal
  transformer, a series or shunt L, C or R, a series line, an open or shorted stub.
  Stored in `FeedChain::match`, in list order.
- **Place**: where a part sits. `Feedpoint` (at the antenna end, before the main line),
  `Along` (at a distance from the antenna along the main line) or `Radio` (at the radio end,
  after the main line).
- **Slice**: a section of the main line between two cut points. Slices are derived, never
  stored and never edited on their own.
- **Electrical sequence**: the derived list of parts and slices, from the antenna toward the
  radio, that every calculation walks.
- **Series line**: a part (kind `SeriesLine`) with its own line type and length. It is not
  the main line and its length does not count toward positions along the main line.

## 2. Data model (`src/model/FeedChain.h`, Qt-free)

The physical model is the single source of truth. The electrical sequence is derived from it
(§3) and is never stored.

```
FeedChain
  line:    optional<FeedLine>          the main line (type, length, custom figures)
  source:  optional<(tag, segment)>    the source it feeds
  match:   vector<MatchElement>        every part, balun included, in list order

MatchElement                           one part (the name predates the balun joining it)
  kind:    SeriesInductor | ShuntInductor | SeriesCapacitor | ShuntCapacitor
           | SeriesResistor | ShuntResistor | Transformer | SeriesLine | OpenStub
           | ShortStub | Balun
  place:   Feedpoint | Along | Radio
  distanceMeters, distanceInFeet       Along only: distance from the antenna along the
                                       main line, and the unit it is written in
  value:   H, F, Ω, or the ratio (Transformer, Balun); unused for lines and stubs
  q:       optional unloaded Q (L and C only)
  line:    FeedLine (SeriesLine, OpenStub, ShortStub only)
  lossDb:  Balun only: fixed loss as a matched pad on its radio side
  id:      runtime-only identity
```

Rules:

1. **One main line.** Positions are measured along it only.
2. **At most one balun.** Any number of transformers. Reading a deck with more than one
   balun line keeps the last one (§6.3).
3. **Ids are runtime-only.** Every `MatchElement` gets a fresh process-unique id when it is
   constructed; copies keep it. Ids are never written to the deck and never compared: two
   chains that differ only in ids are equal. Parsing, saving and reloading therefore never
   makes equal networks compare different. PR C uses ids to keep a part's identity through a
   drag and to synchronise selection; nothing may key on list index or number across edits.
4. **Equality is electrical.** `FeedChain ==` compares the line, the source, and the parts in
   electrical order (§3.1), each part ignoring its id, and ignoring the distance fields unless
   the part is `Along`. Two lists that differ only in the order of parts at different places
   are equal (they evaluate identically); two lists that order parts at the same place
   differently are not.
5. **List order is file order.** The parser keeps the deck's order of match lines, so writing
   back an unchanged or partly changed chain does not move hand-written lines (#40). The list
   order matters electrically only as the tie-break among parts at the same place (§3.1).
6. **Distances are stored independently of the line length.** Changing the line length never
   rewrites a distance (§5).

Helpers in the model: `electricalOrder(chain)` (§3.1), `balunIndex(chain)`,
`partWarnings(chain)` (§5), `partRank(place)`, `effectiveDistance`.

### 2.1 Worked example

The physical system: antenna → series L at the feedpoint → 4:1 balun at the feedpoint →
66 ft RG-213, with an open stub at 10 ft and a shunt C at 25 ft → 2:1 transformer at the radio.

```
list (file order)                     electrical sequence (antenna → radio)
 #a Series L 1.2 µH   Feedpoint        1  part #a            L1
 #b Balun 4:1         Feedpoint        2  part #b            B2
 #c Open stub 2.4 ft  Along 10 ft      3  slice 0–10 ft
 #d Shunt C 120 pF    Along 25 ft      4  part #c            OS3
 #e Transformer 2:1   Radio            5  slice 10–25 ft
                                       6  part #d            C4
                                       7  slice 25–66 ft
                                       8  part #e            T5
```

Deck lines (§6):

```
CM NECWB feed balun 4:1 at=feedpoint loss=0.2dB
CM NECWB feed line RG-213 length=66ft
CM NECWB match feedpoint series-l 1.2uH q=200
CM NECWB match 10ft open-stub RG-213 length=2.4ft
CM NECWB match 25ft shunt-c 120pF
CM NECWB match radio transformer 2:1
```

## 3. Electrical sequence (`src/analysis/FeedChain.h`, Qt-free)

### 3.1 Order

`electricalOrder(chain)` returns the part indices sorted **stably** by
`(rank, requested distance)`, where rank is Feedpoint 0, Along 1, Radio 2 and the requested
distance counts only for Along. Ties keep list order. Sorting uses the *requested* distance,
not the effective one, so parts past the end of a short line keep their physical order.

### 3.2 Slices

`electricalSequence(chain)` (which replaced `chainParts`) walks the ordered parts and cuts the
main line at each Along part's **effective distance** `min(distance, line length)`:

- Feedpoint parts, then the slice from 0 to the first cut, then the part, the next slice,
  and so on, then the slice from the last cut to the line's end, then the Radio parts.
- A slice is emitted only when it has positive length, except that a line that yields no
  slice at all (length 0, or every part at 0) still yields one zero-length slice, so the line
  always appears in the sequence and the path, as it did before.
- Without a main line, Along parts sit at 0, between the Feedpoint and Radio parts, in their
  sorted order (§5).

Each step is a `ChainStep{kind Part | Slice, index, fromMeters, toMeters}`; Part steps carry
the part's index into `match`.

### 3.3 Evaluation

Every consumer goes through `electricalSequence` and `chainStepTwoPort`, so the path, the
impedance at either plane, the chain loss, the SWR plots, the key numbers, the Smith CSV and
measured de-embedding cannot disagree:

- **Forward** (feedpoint → radio, `chainPath`, `FeedPlanes::model`): start from the feedpoint
  impedance and for each step `Z = inputImpedance(step, Z)`. `chainPath` samples each step by
  `fraction` (a slice by length, a part as `matchElementTwoPort` scales it).
- **Backward** (radio → feedpoint, de-embedding measured data): cascade the steps from the
  radio end, `T = S_n · … · S_1`, then `loadImpedance(T, Z_radio)`.
- **Loss**: `powerLossDb(T, Z_feedpoint)`: the matched loss plus what mismatch adds. It is
  not small in general (§4.4).
- A slice is `lineTwoPort(spec, (to − from) · fraction)`. Splitting the line into slices is
  exact: k slices with no parts between them equal the whole line to rounding (tested to
  1e-12 relative, lossless and lossy).

Old #37/#38 decks give exactly the sequence `chainParts` gave: feedpoint parts in file order,
the feedpoint balun, the line, the radio balun, the radio parts in file order. A test checks
every legacy combination.

## 4. Balun and transformer rules

### 4.1 Physics

- Ratio is **antenna side : radio side, as impedances**: a 4:1 balun turns 200 Ω at the
  antenna into 50 Ω at the radio. Port 2 faces the antenna, port 1 the radio.
- One electrical primitive behind both: an ideal transformer of that ratio, and for the balun
  a matched pad of `lossDb` on its radio side: `cascade(matchedPad(loss, Zpad),
  idealTransformer(ratio))`. A transformer is the same with no pad.
- They stay separate user-facing kinds: the balun marks the balanced/unbalanced boundary, has
  a loss, and has its existing deck syntax; a transformer is an ideal matching part.
- Adjacent transformers or baluns multiply their ratios. Nothing depends on neighbours.

### 4.2 Pad impedance (legacy rule, kept)

The impedance the balun's pad is matched to depends only on the balun's own place:

| Balun place | Main line | Zpad |
|---|---|---|
| Feedpoint | present | line's nominal real Z0 |
| Along | present | line's nominal real Z0 |
| Radio | any | chart reference impedance |
| any | none | chart reference impedance |

With ladder line (450 Ω) and a balun at the feedpoint, the pad is matched to 450 Ω, which is
right for a balun feeding ladder line.

### 4.3 Equal-position order and its serialization

Parts at the same place are electrically ordered by list order, and the balun is an ordered
part like any other: a stub just before the balun and a stub just after it are different
circuits. The user rejected a fixed balun tie rule; same-place order, the balun included,
is explicit, reorderable (PR B) and saved.

Serialization keeps every existing deck byte-identical and needs one runtime model only:

- **Legacy spelling** `CM NECWB feed balun <ratio> at=feedpoint|radio [loss=<dB>]` means the
  legacy position: **last** of the Feedpoint parts (at=feedpoint) or **first** of the Radio
  parts (at=radio). It is placed **after all lines are read**: appended to the end of the
  list (feedpoint) or inserted at the front (radio); with the stable sort this is exactly
  the legacy order, wherever the line stands in the deck (a feed balun line above feedpoint
  match lines still follows them; a test pins this).
- **Ordered spelling** `CM NECWB match <place> balun <ratio> [loss=<dB>]` places the balun
  among the match lines in file order, like any other part. `<place>` may be feedpoint, radio
  or a distance.
- **The writer chooses**: the legacy spelling when the balun is at Feedpoint and last of the
  Feedpoint group, or at Radio and first of the Radio group (so all #37/#38 decks keep their
  text); otherwise the ordered spelling, written in sequence with the other match lines.
  When the deck already spells the balun that counts as a match line
  (`FeedChainRead::orderedBalun`), `withFeedChain` keeps that spelling even where the legacy
  one would do, so a hand-written line is never respelled by an unrelated edit. A
  balun Along the line always uses the ordered spelling; `feed balun at=10ft` is refused with
  a message that names the ordered spelling.
- A deck with the ordered spelling opened in a build without PR A: the line is an unknown
  match kind, reported by Model Check and kept by Feed-page edits (#40); that build simply has
  no balun.

### 4.4 Mismatch

A matched pad terminated in something other than Zpad dissipates more than its nominal loss.
This is physical and is not small in general: a 6 dB pad matched to 50 Ω, loaded with 500 Ω,
gives a power ratio of 10.6198 dB (4.62 dB above nominal), the same with 5 Ω. Tests pin these
values (§11). Do not describe the mismatch loss as negligible anywhere.

## 5. Positions and length rules

- Distances are measured **from the antenna along the main line**. The Feed page shows the
  remaining distance to the radio beside it (`… · 41 ft from radio`).
- A distance is ≥ 0 and finite, stored in meters with a feet flag, written with 10
  significant digits in its own unit (`10ft` stays `10ft`).
- **Endpoint versus distance.** Feedpoint and Radio are attachments, not distances. A Radio
  part follows the radio when the line length changes. An Along part keeps its requested
  distance. `Along 0 ft` is just past the Feedpoint parts and the feedpoint balun, on the
  line side; `Along <length>` is just before the Radio parts. Neither becomes an endpoint by
  itself; changing between endpoint and distance is always an explicit choice.
- **Past the end.** A distance greater than the line length is evaluated at the end, keeps its
  requested value, and gives a Model Check warning on its line naming both:
  `Shunt C at 80 ft is past the end of the 66 ft line: worked out at 66 ft`.
- **No line, or length 0.** Along parts collapse to 0 in their sorted order and warn:
  `Shunt C at 25 ft has no line to sit on: worked out at the feedpoint end, after the
  feedpoint parts` (with a line of length 0: `… is on a line of length 0: …`; a part at
  exactly 0 on it is not warned about). Removing or zeroing the line never deletes,
  converts or rewrites a part.
  The Feed page shows the same warning while it applies (PR A: a note under the line; PR B:
  on the part rows), so an intentional removal explains the collapse.
- The series line is a part, not part of the main line: a 5 ft series line at 10 ft does not
  move a part at 20 ft, which stays 20 ft along the main line.
- The out-of-range and collapse warnings come from one Qt-free function,
  `partWarnings(chain)`, used by Model Check (with line numbers) and the Feed page.

## 6. Grammar (`src/nec/FeedChainComment.*`)

### 6.1 Lines

One grammar, a strict superset of #37/#38:

```
CM NECWB feed balun <ratio> [at=feedpoint|radio] [loss=<dB>dB]
CM NECWB feed line <type> length=<len> [z0=<Ω>] [vf=<0..1>]
CM NECWB feed loss <dB>dB/100ft@<MHz>MHz [<dB>dB/100ft@<MHz>MHz]
CM NECWB feed source <tag> <segment>
CM NECWB match <place> <kind> <value or line> [q=<Q>] [loss=<dB>dB]

<place> := feedpoint | radio | <number>ft | <number>m
<kind>  := series-l | shunt-l | series-c | shunt-c | series-r | shunt-r
         | transformer | line | open-stub | short-stub | balun
<len>   := <number>ft | <number>m
```

Words are case-insensitive. `loss=` on a match line belongs to the balun only (`match …
balun 4:1 loss=0.2dB`) and, as before, to a custom line or stub (`loss=…dB/100ft@…MHz`).

### 6.2 Writer

`feedChainLines` writes: the legacy balun line if the legacy spelling applies (§4.3), the
line, its loss line for a custom line, the source, then every match line in list order (the
balun among them when it uses the ordered spelling). Positions: `feedpoint`, `radio`,
`<d/0.3048>ft` or `<d>m` by the part's feet flag, 10 significant digits.

### 6.3 Reader

- Match lines are read in file order into the list. A legacy balun line is placed as §4.3
  says.
- More than one balun line: the last one read (either spelling) is the balun. Two legacy
  lines behave exactly as before (no message; the earlier one is overridden like any feed
  item). When a match-spelled balun line is involved, the overridden line is marked
  "ignored" (kept as written on edits, excluded from the match-line alignment) and Model
  Check reports it: `A feed system has one balun: line N's counts, not this one`.
  An overridden line is kept only while it stays overridden: if writing the chain would let
  one count (the balun removed, or the counting one written above it), `withFeedChain`
  removes every balun line but the counting one and writes again, so the deck never reads
  back a balun other than the chain's.
- A bad place (negative, not a number, no unit, `10` alone) is a Model Check issue on its
  line: `Match part: unknown place "10"; expected feedpoint, radio or a distance such as 10ft
  or 3m`. The line is kept on edits (#40).
- Position warnings (§5) are Model Check warnings on the part's line.

### 6.4 Compatibility and preservation

- Every #37/#38/#40 deck reads to the same electrical sequence and writes back
  byte-identically; opening and saving rewrites nothing (Save writes the editor text;
  `withFeedChain` runs only on a Feed-page edit).
- #40 protections stay: unreadable and unknown lines are kept where they are; unchanged lines
  keep their spelling; a changed line is replaced where it stands; feed items match their
  last line; exact values survive untouched fields; a click changes nothing.
- NECWB comments never reach the solver; moving a part changes neither the solver input nor
  `solverDeckIdentity` (tested).

## 7. Interaction rules (PR C)

- **Selection first.** Unselected parts show only their path and label. A click on a part's
  path or label selects it and changes nothing. Normal chart Fit, pan, wheel zoom, point
  selection, double-click Fit and the Measured menu keep working.
- **Handles only on the selected part.**
  - Value handle: filled circle, radius 5 px, at the part's output (radio-side) end, in the
    part's family colour with a white ring.
  - Position handle: only for Along parts; a square of 7 px at the part's input (antenna-side)
    end, on the main line's trajectory, in the line colour with a white ring.
  - Hit areas about 8 px. The selected part's handles win over everything else.
  - Cursor and tooltip say which: "Drag: C4 value", "Drag: C4 position along RG-213".
- **Overlapping handles** (an open stub at 0 length, a matched line): the value handle wins a
  press; holding Shift while pressing picks the position handle; the Feed page's fields and
  the network strip remain an alternative for either. Repeated clicks on stacked labels cycle
  the selection.
- **Drag transaction.** On press: snapshot the part id, handle kind, the original chain, the
  feedpoint impedance at At: and the frequency. Live solves arriving mid-drag do not change
  the snapshot. Nothing changes until the pointer passes `QApplication::startDragDistance()`
  (PR 0). Esc restores the snapshot. Release commits one Undo step only if the chain changed.
  Returning to the press point restores the exact chain (PR 0).
- **Position dragging** uses the real lossy model and projects onto its trajectory:
  - With the dragged part removed, compute Z before the part for x between its clamp limits
    through the actual slices, sampled adaptively (at least 64 samples per half wavelength),
    mapped to Γ on screen.
  - Each move searches only near the current x, within a quarter wavelength each way, for
    the nearest trajectory point to the pointer in screen space. This follows continuous
    electrical phase, so it cannot jump by half a wavelength on a long line or a tight
    lossy spiral; a line whose Z0 differs from the chart's needs no special case.
  - The position is **clamped between the neighbouring Along parts** (or 0 and the line
    length). Parts never cross mid-drag, so numbers never change under the pointer. Parts
    clamped together keep their electrical order: where list order would break the tie the
    other way, the dragged part alone moves in the list next to its neighbour, on the side it
    was on (decided for PR C, §16). Reordering is explicit, on the Feed page.
  - Nearly matched line: if the trajectory over half a wavelength spans less than 12 px,
    position dragging is off for that part, its handle is hollow, and the tooltip says "Line
    is matched here: set the position on the Feed page".
- **Value dragging** keeps `elementForImpedance`. Improving it with a 1-D Newton refinement on
  the real lossy model is a separate later PR.
- **Selection sync** is by part id between chart, network strip and Feed page, never by
  number.

## 8. Feed page layout (PR B)

The main line is configured once on top; below it one physical list in electrical order,
with read-only derived slice rows and the ANTENNA and RADIO ends. The selected part's fields
are below the list. It fits the existing narrow properties pane; MainWindow gains no logic.

```
Source  [First source      ▾]
Line    [RG-213 ▾]  Length [ 66   ] ft
── Network  (antenna → radio) ─────────
   ANTENNA
 ▸ L1  Series L    1.2 µH    Feedpoint
   B2  Balun 4:1   0.2 dB    Feedpoint
   ┃   RG-213      10 ft     0–10 ft
   OS3 Open stub   2.4 ft    at 10 ft
   ┃   RG-213      15 ft     10–25 ft
   C4  Shunt C     120 pF    at 25 ft
   ┃   RG-213      41 ft     25–66 ft
   T5  Transformer 2:1       Radio
   RADIO
 [+ ▾] [−] [↑] [↓]        ↑↓: same place, then the next place (§19.6)
── C4  Shunt C ─────────────────────────
 Value [ 120   ] pF     Q [ Ideal ]
 At    ( ) Feedpoint end
       (•) Along line [ 25    ] ft  · 41 ft from radio
       ( ) Radio end
```

- The balun is a row like any part; its ratio and loss are its fields. The separate balun
  controls at the top go away.
- (Changed in §19.6: at the edge of its place a part now moves to the next place.)
  ↑/↓ swap only with the neighbour at the same place (same endpoint, or same distance), the
  balun included; that is the only way to reorder equal positions.
- `+` inserts after the selection at the same place; with nothing selected, last at the
  feedpoint. A second balun cannot be added (the menu item is disabled while one exists).
- A slice row selects the main line, highlights all its slices on the chart and focuses
  Length. Slice rows cannot be removed or moved.
- Past-the-end and no-line warnings show on the affected rows and in the part's fields.

## 9. Colours and labels (PR D, colours replaced in the polish)

Family colours are kept (user decision), always combined with labels, line styles and
selection emphasis so colour is never the only cue. PR D's muted set (plum, olive, ochre,
teal, blue-grey, brown) blurred together on thin arcs; the polish (§18) replaced it with bold
hues derived from the Okabe-Ito colour-blind-safe qualitative set, and drew the arcs thicker.

| Family | Label | Okabe-Ito start | Final, light Base | Final, dark Base | Line style |
|---|---|---|---|---|---|
| Main line slices | (none; "RG-213" once) | grey | #737373 | #A3A3A3 | solid |
| Balun, transformer | B, T | reddish purple #CC79A7 | #A8487F | #E08FBE | solid |
| Inductor (series or shunt) | L | bluish green #009E73 | #007A5A | #19C496 | solid |
| Capacitor (series or shunt) | C | orange #E69F00 | #B46B00 | #E69F00 | solid |
| Resistor (series or shunt) | R | vermillion #D55E00 | #8C2D00 | #FF7F4D | solid |
| Open / shorted stub | OS / SS | blue #0072B2 | #0068A8 | #4FB0F0 | solid |
| Series line | TL | grey | #737373 | #A3A3A3 | dashed |

The Smith chart's own traces changed with them (`chartTraceColor`), so no part shares a hue
with a trace: the model trace is near-black #1E1E1E (dark Base #F2F2F2), the measured trace
dark yellow #6E6200 (dark Base Okabe-Ito yellow #F0E442), the SWR circle light grey #B4B4B4
(dark Base #666666, its label drawn in the text colour). Okabe-Ito sky blue is left out: it
sits too close to the theme highlights (#308CC6, #3DAEE9, #2A82DA).

Checks (computed for the PR, the first two asserted by the smoke test):
- Contrast on white (light) and #2A2A2A (dark): light parts 4.2–7.4:1 (capacitor lowest);
  dark parts 5.7–8.5:1. The smoke test asserts 4:1.
- CIE76 ΔE between families: 28.5 or more on both sets; part to trace 31.8 or more. The smoke
  test asserts 25 between families and between each family and each trace colour.
- Colour-blind simulation (Machado 2009, severity 1): the closest pair is the main line
  against the transformer under deuteranopia (ΔE 7.4 light, 8.1 dark); protanopia 14.5 /
  17.9, tritanopia 11.2 / 11.9. PR D's set fell to 2. The main line has no label and a part
  always has one, so that pair stays readable.
- Arcs: parts 3 px, slices 2 px, the selected one 1.5 px heavier inside a 7.5 px ring.
- Secondary source traces (red, green, purple, orange, shown at the antenna with several
  sources) keep their colours; they never carry a feed-system path.

- The measured marker is a diamond, so diamonds are not used for chain handles.
- Labels number parts in electrical order across all families: B1 L2 C3 OS4 SS5 T6 TL7. The
  main line has no number. Hovering any slice highlights all slices.
- The selected part is emphasised by weight (thicker), a white outline and its handles,
  independently of colour.
- ANT and RADIO markers at the path's ends, and small direction arrows at each part's end
  (antenna → radio).
- The readout gains one line for the selected part: input → output impedance and its loss.
- Image export adds one elided caption line with the chain.
- ANT and RADIO at the same point (or within 16 px) are labelled on opposite sides of it, ANT
  above left and RADIO below right, on the chart and in exported images (polish, #46).
- The readout's "Chain loss -0.00 dB" negative zero is fixed here.
- All built in PR D (§17).

## 10. Network strip (PR D)

A compact, collapsible horizontal strip directly below the Smith chart (the readout is drawn
inside the chart, at its top right, so the strip is simply under the chart):

```
ANT → B1 4:1 → 10 ft → OS2 2.4 ft → 15 ft → C3 120 pF → 41 ft → RADIO   [▾]
```

- Each part chip carries its family colour and label; slice items are plain text. Hover
  highlights the part's arc on the chart; click selects it (synchronised by id with the chart
  and Feed page). It reaches parts whose arcs overlap or vanish (a stub of length 0).
- Qt implementation: a `NetworkStrip` widget owned by `SmithChartView`, placed in its layout
  under the chart. Inside, a `QScrollArea` with horizontal scrolling only, holding checkable
  chips, slices as `QLabel`s. One row high (font height + padding); it scrolls horizontally on
  narrow windows and keeps the selected chip visible (`ensureWidgetVisible`). A checkable
  toolbar button collapses it to nothing; the state is saved in QSettings. Chips are
  focusable, have accessible names ("C3, Shunt C 120 pF, at 25 ft"), and Left/Right move the
  selection. As built, see §17 (no scroll bar, drawn chips, selection kept by hand rather than
  by an exclusive group).
- The Feed page remains the detailed editor; the strip only selects.

## 11. Measured and historical overlays

(The historical overlay is called the **compared run** in the UI since §19: "Compare with
run…". "Measured" always means an analyzer file.)

Four networks are distinct: (a) the network present when a measurement was made, (b) the
network being tuned, (c) the network used for de-embedding, (d) the plane shown. Today
(b) = (c).

- A measurement shown at the plane it was measured at is never moved by tuning.
- A measurement shown at the other plane is moved through the **current** feed system.
  Tuning the network therefore moves a measurement "taken at the radio" when it is shown at
  the feedpoint. This is documented in the user guide and locked by tests (PR 0) for all four
  measured-at × shown combinations, before and after a chain edit.
- The historical overlay is moved through the current feed system too: it compares antennas,
  not feed systems. No historical feed-system comparison is planned.
- Since §19 the feed system is recorded with the file when it is loaded or its "measured
  at" changes (its canonical lines and their hash, saved per model and file). This PR uses
  only the hash, to label the misleading view and warn when the feed system has changed;
  the math is unchanged.
- alpha.8: those lines become the frozen "measured through" network, so a measurement is
  de-embedded through the network it was measured with (§19.8).

PR A must keep those tests passing unchanged; positioned parts change nothing in how planes
are chosen.

## 12. Tests

### 12.1 PR A (core, `tests/CoreTests.cpp`)

- Legacy order: for every combination of feedpoint parts, balun (none, feedpoint, radio),
  line (none, present), radio parts, the new sequence equals the old `chainParts` order.
- Legacy round trip: every #37/#38 line reads and writes back byte for byte; a hand-ordered
  legacy deck evaluates the same and writes back unchanged.
- Ids: unique on construction, kept by copies, ignored by `==`; parse → write → parse gives
  an equal chain.
- Equality: parts at different places in different list order compare equal; parts at the
  same place in different order do not.
- Split-line equivalence: a line cut into k slices by k − 1 open stubs of length 0 (which
  do nothing) equals the whole line to 1e-12 relative, lossless and lossy RG-213, for
  k = 1, 2, 7.
- Sequence: parts at the endpoints and along; two and more parts along; parts sharing a
  distance keep list order; balun at the feedpoint, along and at the radio, with the pad Z
  rule; zero-length slices skipped, but a zero-length line still appears once.
- Same-position balun order: a stub before vs after the balun at the same distance gives
  different results, and each order round-trips through the deck; legacy spelling chosen only
  for the legacy positions.
- Grammar: every place form (`feedpoint`, `radio`, `10ft`, `3.2m`, case-insensitive), bad
  places refused with the message, `feed balun at=10ft` refused, balun as a match line with
  and without loss, distances written in their own unit with 10 significant digits.
- Out of range: a part past the end evaluates at the end, keeps its distance, warns with the
  effective position; no line or length 0 collapses to 0 and warns; nothing is rewritten.
- Unknown and overridden lines kept on edit; a newer-grammar line kept by this build. (The
  #40 tests used `match 10ft open-stub …` as their "newer" line; PR A makes it readable, so
  they now use `match 10ft choke 5kohm`, a kind no build reads yet.)
- Forward/inverse on the worked example's chain: feedpoint → radio → feedpoint returns the
  start; the path ends at the radio impedance; a measurement at the radio shown at the
  feedpoint is de-embedded back to the start; the chain loss is at least the balun's.
- Solver input and `solverDeckIdentity` unchanged when a part moves.
- **Single shorted stub, hard-coded expectations** (lossless custom 50 Ω line, VF 1, so one
  wavelength is c/f; at 14.2 MHz λ = 21.112145 m). Expected values are written in the test as
  numbers, never computed through `lineTwoPort`:
  - **R_L = 100 Ω.** z_L = 2, y_L = 0.5, Γ_L = 1/3 ∠ 0°, SWR 2.
    The g = 1 circle is reached at βd = arctan(±√2):

    | | βd | d/λ | y at d | b_stub | stub βl | l/λ |
    |---|---|---|---|---|---|---|
    | 1 | 54.7356° | 0.1520434 | 1 + j0.7071 | −0.7071 | 54.7356° | 0.1520434 |
    | 2 | 125.2644° | 0.3479566 | 1 − j0.7071 | +0.7071 | 125.2644° | 0.3479566 |

    With the stub: Z = 50 + j0 Ω, SWR 1.000. Here d = l, a coincidence that would hide a
    swapped-variable bug, hence the second case.
  - **Z_L = 25 − j25 Ω.** z_L = 0.5 − j0.5, y_L = 1 + j1 (already on g = 1),
    Γ_L = 0.4472136 ∠ −116.5651°, SWR 2.618034.
    - Solution 1: d = 0 (the endpoint case: the stub at `Along 0`), shorted stub
      l = 0.125 λ.
    - Solution 2: βd = arctan 2, d = 0.1762082 λ, y = 1 − j1, shorted stub l = 0.375 λ.
    - With the stub: 50 + j0 Ω, SWR 1.000.
  - Each case also reads the admittance just before the stub off the path and checks it is
    the hard-coded y, on g = 1 (Re y = 1 to 1e-8).
- **Lossy RG-213** (preset, 14.2 MHz, 0.6608 dB/100 ft, VF 0.66, λ_g = 13.934 m,
  Zc = 50.0008 − j0.2488 Ω), 100 Ω load, the lossless solutions placed by distance with
  stubs of the lossless length: the match is no longer exact. Expected, from an independent
  RLGC calculation (Python, written from the preset's two loss points, not from the C++):
  - solution 1: Z after the stub 49.70500 + j0.19836 Ω, SWR 1.0071563;
  - solution 2: Z after the stub 48.59753 − j0.96627 Ω, SWR 1.0351523.

  The design review's estimate of "about 1.01 to 1.02" was loose (its table mixed in
  positions re-solved on the lossy line); these are the values to trust. Only a joint 2-D
  solve over (d, l) on the lossy model reaches 50 + j0.
- **Large mismatch**: a 1:1 balun with 6 dB loss, Zpad 50 Ω, antenna 500 Ω → chain loss
  10.6198314 dB (and 5 Ω → the same); 50 Ω → 6.0000 dB. A 4:1 balun with the antenna at
  2000 Ω gives the same 10.6198 dB. Along the line, Zpad is the line Z0.

### 12.2 PR A (smoke)

- The existing #37/#38/#40 smoke checks pass unchanged (drag safety, exact values, planes,
  overlays).
- `feed positions` (results group): a deck with a match-spelled balun ahead of a feedpoint
  shunt C, a part along the line and one past its end. Untouched: no write, the past-end
  warning shown. Line made longer: only the line's line changes, the warning goes. The
  series L moved Along and given 30 ft: written `match 30ft series-l`, "70 ft from the
  radio" shown, the balun still ahead of the shunt C. Line removed: the along parts stay
  written and the page warns. (Disabling the balun's id anchor makes this step fail.)

### 12.3 PR B (smoke)

Physical list rows in electrical order with ANTENNA, slices and RADIO; ↑/↓ only within the
same place, including the balun, and the order is saved; second balun refused; slice row
selection; warnings on rows; remaining distance to the radio shown; exact values kept.

### 12.4 PR C (core and smoke)

Projection continuity on a 10-wavelength lossy line (x never jumps more than one sample step
per move); matched-line case disables position dragging; clamping at neighbours; click
selects without change; below-threshold drag no change; Esc restores; one Undo per drag;
value vs position handle choice, including Shift for overlapping handles; selection synced
chart ↔ Feed page by id; live solve mid-drag does not move the drag; no stale results after
any chain edit; Fit, pan, zoom, point selection and measured interaction unaffected.

### 12.5 PR D (smoke)

Labels with 10 or more parts on a narrow chart; network strip collapse, scroll, hover
highlight, click select and sync; family colours applied and the contrast rule checked in a
test; ANT/RADIO markers; export caption; no "-0.00". (Built as `feed presentation`, §17.)

### 12.6 Polish (smoke, §18)

Group `feed` (`tests/PlotSmokeFeed.cpp`) and `network strip after runs` (results group):
strip refilled after two runs with an edit between, Undo, Redo and a frequency change; spin
box stepping under Fusion, Windows, windowsvista and windows11 (skipped where a style is
missing) plus a proxy style with side-by-side arrows that fails the old style sheet, and the
step sizes; readout inside the widget and clear of the markers at 430 and 1100 px, light and
dark, both ends, with a measured file; coincident ANT/RADIO labels apart; Show at and
Measured texts with the saved values; summary with both SWRs, chain loss and Show at,
matching the chart readout; legend present and following the frequency; path tooltips; the
hint shown once; hover both ways with no selection or Undo change; palette distinctness and
contrast on both sets; Parts labelled and the controls fitting 430 px; the strip with a feed
system and no results.

### 12.7 Measured (core and smoke, §19)

Core (`tests/CoreTests.cpp`): `testMeasuredSamples` (dropped samples counted, `gapBefore`,
option line kept, `measuredSampleNear` in a hole, at the edges, outside, one sample, none;
`finiteImpedance` and the planes never passing a non-finite value); `testFeedChainFingerprint`
(same network listed differently gives the same lines and hash, electrical order, a changed
part changes the hash, no chain, the saved FNV-1a values); `testFeedPartSteps` (↑ from the
radio to the feedpoint place by place and ↓ back, landing last and first, distance and unit
taken from the parts there, the deck round trip, no line, an empty line, disabled ends).

Smoke, group `measured` (`tests/PlotSmokeMeasured.cpp`): one measurement on the Smith chart,
SWR plot, impedance plot and thumbnail, loaded from the Smith chart's and the sweep plots'
Load… (a real file dialog answered by the test) and from File → Load Measurement…; Show
from either menu and a click on either legend entry hiding and showing it everywhere;
Remove; the renamed "Compare with run…" controls and no "Overlay" left in the window; Info…
contents in every measured-at × Show at case, not modal, closing with its view and on
Remove; the estimate label in the readout, legends and summary tooltip, the changed-feed-
system warning and its tooltip, the recorded lines and hash saved and reloaded, re-recorded
when "measured at" changes; Δf, "no measurement" in a hole and outside the file, the
per-trace "outside range"; dropped samples breaking the Smith, SWR and impedance traces and
counted in Info…, no inf or nan; the load / at radio / remove / load / reopen sequence and the
replace sequence; ↑/↓ on the Feed page with and without a line, one commit a press, the
disabled ends, the tooltips, At following; the selected-frequency caption inside the plot
area and clear of the legend at three sizes and three cursor positions. `results`: the
measured readout lines and the Feed page's ↑/↓ enabled states follow the new rules.

## 13. Ownership

| Concern | Owner |
|---|---|
| Physical model, order, warnings | `model/FeedChain` (Qt-free) |
| Electrical sequence and evaluation | `analysis/FeedChain` (`electricalSequence`, `chainStepTwoPort`) |
| Part two-ports, inverse value, position projection | `analysis/MatchNetwork` |
| Grammar | `nec/FeedChainComment` |
| Model Check | `nec/NecModelChecker` |
| Drag transaction, selection bridge | `SmithChartView`, `ResultsController` |
| Rendering, hit testing, strip | `SmithChartWidget`, `NetworkStrip` |
| Feed page | `FeedChainEditor`, `MatchNetworkEditor` |
| ↑/↓ across places | `model/FeedChainEdit` (`stepPart`, `canStepPart`) |
| The one measurement, shown/hidden, recorded feed system | `ResultsController` (`ResultState::measured`, a `MeasuredState`) |
| Measured ▾ and Info… | `ui/analysis/MeasuredMenu` (one class, on the Smith chart and the sweep plots) |
| Coverage rule, dropped samples | `analysis/Touchstone` (`measuredSampleNear`, `measuredImpedances`) |
| Feed-system fingerprint | `nec/FeedChainComment` (`feedChainFingerprint`, `feedChainHash`) |

MainWindow gets no new logic (File → Load Measurement… is one action calling
`ResultsController::chooseMeasured`).

## 14. PR A specifics

- `FeedChain::balun`, `FeedBalun` and `BalunPlace` are gone; the balun is a `MatchElement` of
  kind `Balun` in `match`. `chainParts`/`ChainPart` became `electricalSequence`/`ChainStep`.
- The Feed page keeps its balun controls for now (PR B replaces them). It remembers the
  balun exactly (all fields and its id) and **the id of the part listed right after it**,
  and puts it back ahead of that part wherever it is now listed (falling back to the count
  of parts before it if that part was removed; last if it was last). So moving or editing
  another part never moves the balun past a part it was not moved past. When its At changes
  it goes next to the line at the new end (last at the feedpoint, first at the radio, last
  along). Its At offers Feedpoint end, Along line (with a distance box) and Radio end.
- `MatchNetworkEditor::setElements` with parts equal to its own keeps the list but takes the
  new ids, so the Feed page's id anchor stays valid after a commit is read back.
- When `setData` finds the page already equal to the deck's chain it does not redraw, but
  `adoptChain` takes the deck's exact values, balun anchor and ids as the page's baseline,
  so an untouched field never gives back an older value. A change of display unit converts
  the balun's current distance (not the loaded one) and makes it the baseline. Match parts'
  distances live in the network editor's own parts and were already converted correctly.
- A part's distance box shows "N ft from the radio", or the warning when the part is past
  the end or there is no line; a red note under the line lists `partWarnings`.
- The match part's At offers Feedpoint end, Along line (with a distance box) and Radio end.
- The Smith chart treats the balun as before: no handle, neutral colour, no number; match
  parts keep their numbers (1-based among non-balun parts in list order) until PR D.
  (Superseded by PR B, §15: every part, the balun included, now carries its family label.)
- The model tree summary lists along-line parts.

## 15. PR B specifics

- **Edits by id** (`model/FeedChainEdit`, Qt-free): `insertPart` (after the selected part, at
  its place and distance; with none, last at the feedpoint end), `removePart`,
  `moveNeighbour`/`movePart` (only with the electrical neighbour at the same place, the
  balun included), `setPartPlace` (next to the line at the new place, as PR A did),
  `canAddBalun`, `changedPart` (the one part a chart drag changed) and `FeedSelection`
  (none, a part by id, or the main line).
- **`movePart` moves, it does not swap list entries.** The part is taken out and put back
  right before (↑) or after (↓) its neighbour in the list. That swaps the two electrically and
  leaves every other part where it was listed, so `withFeedChain` rewrites no other line.
  (Swapping list entries was electrically the same but moved hand-written lines: a legacy
  feedpoint balun moved ahead of a series L sent the series L's line to the end of the
  block.)
- **Labels** (`model::partLabels`): family prefix (§9) and number in electrical order across
  all parts, the balun included. The Feed page, the Smith chart's path labels and the model
  tree's tooltip all use it, so they cannot disagree. This is the labelling half of §9,
  brought forward so the page and chart match; colours, markers and the strip stay in PR D.
- **Rows** (`analysis::networkRows`): ANTENNA, then `electricalSequence` as part and slice
  rows (each part with its label and its `partWarnings` text), then RADIO.
- **Feed page**: Source, Line and Length (and a custom line's figures) on top; the
  balun's own controls and the PR A balun anchor (`shownBalun_`, `balunAhead_`, `balunSlot_`,
  the balun distance box) are gone, as the balun is a row of the list and its ratio, loss
  and place are the part's fields. The red note under the line is gone: a warned part's row
  is red with ⚠, its tooltip and its distance note give the warning. `+ ▸ Balun` is disabled
  while a balun exists. A slice row selects the main line (every slice row highlighted),
  focuses Length, and cannot be removed or moved.
- **Exact values**: a part's field writes only that field, so an untouched value (a ratio or
  capacitance finer than its box) stays exact; the line keeps PR A's exact-length rule. A
  change of display unit redraws each part's distance from what it is now, the balun's
  included (the #41 test, now on the list).
- **Selection sync**: the Feed page sends its selection to
  `ResultsController::setFeedSelection` → `SmithChartView`, which draws the selected part's
  path, or every slice for the main line, heavier inside a ring in the base colour. A drag on
  the chart selects the part it changed (`changedPart` on the first step) on the Feed page,
  which passes the selection back to the chart. A drag cancelled with Escape keeps that
  selection; the chain goes back as before. Clicking a path to select it is PR C.
- **Parts that read the same** after a commit keep the page's fields and take the deck's
  ids, the selection following its part. After another change (Undo, a raw edit) a selected
  part that is gone hands the selection to the part now listed where it was, when it is of
  the same kind; else nothing is selected.
- **One length unit on the page**: the list's slices, part places, stub and line lengths,
  warnings, distance notes and the Length box all use the app's length unit
  (`partWarnings`/`networkRows` take it); the deck keeps each value exactly, in the unit it
  is written in. Model Check keeps the written units.
- **Layout**: the page is a column (line form, heading, network block, note), so it asks for
  the height they all take and the properties pane scrolls instead of squeezing the list into
  its button row. (A form layout with a spanning network row understated its height for
  width on narrow columns.)
- **Wheel**: spin and combo boxes on the Feed page and the setup pages take the wheel only
  with the keyboard focus (`ui/WheelGuard`), so scrolling the pane never edits a field.
- **One set of part ids.** The Feed page and the results are given two reads of the deck (the
  authored and the resolved), equal networks with different ids, and `ResultsController::
  setFeedChain` keeps its ids for an equal chain. So the page is the owner: after `setData` it
  sends its chain through the preview, and `ResultsController::previewFeedChain` takes the
  ids of an equal chain (`model::adoptPartIds`, matched in electrical order) without working
  anything out again. A deck read reaching the results later keeps the page's ids.
- **Values a part cannot have.** A match or feed balun line whose value is a number out of
  range (a ratio, L, C or R not above 0, Q not above 0, a negative balun loss or stub/series
  line length, a custom stub line's Z0 not above 0 or VF outside (0, 1]) is read as the part
  it says, not refused: it stays in the list, red with ⚠, its fields saying why, and Model
  Check reports it on its line (`model::partProblem` through `partWarnings`). It is written
  back unchanged. The calculation refuses it (`chainStepTwoPort` gives nothing), so the feed
  system cannot be worked out until it is changed, as with any part that cannot be worked out:
  no radio-plane values, and the path stops before it. A value that is not a number, an
  unknown kind and a bad place stay unreadable lines, kept as written (§6.3, #40); a bad main
  feed line too. The page cannot make such a value: the ratio and capacitance boxes hold at
  0.01 and the others at 0.0001 (a box rounds its minimum to its decimals, so 0.0001 at 2 or 3
  decimals had let a wheel take a balun's ratio to 0, which the reader then refused, so the
  balun left the list). A value typed and entered counts even when the box already shows it,
  so the deck's out-of-range value can be replaced by the box's least.

## 16. PR C specifics

- **Model** (`model/FeedChainEdit`): `positionLimits(chain, id)` gives the distances an Along
  part can be dragged between: its Along neighbours in electrical order by their requested
  distances, else 0 and the line length; nothing for a part not Along, no line or length 0, or
  a part whose neighbour toward the antenna is past the end. `setPartDistance(chain, id, m)`
  sets the distance in the part's own unit; at a neighbour's distance, where list order would
  put the part on the neighbour's other side, it moves only the dragged part in the list next to
  that neighbour, on its own side (user decision: no fixed gap, no crossing). Its deck line then
  moves with it; no other line changes.
- **Track** (`analysis/MatchNetwork`): `positionTrack` works out Z just before the part with
  the part placed at its lower limit, by walking `electricalSequence` and `chainStepTwoPort` up
  to it (the part itself left out, so a part with a bad value still has a track). Between the
  limits only the main line lies, so Z(x) is that impedance carried along
  `lineTwoPort(x − lower limit)`: exact, lossy, any Z0. Stored as Γ at the chart's Z0, 64
  samples or more per half wavelength. `trackReflection` evaluates it at any x, also past the
  limits.
- **Projection**: `projectPosition(track, x, Γpointer)` samples x ± λ/4 along the line carried
  past the limits, takes the nearest point (interpolated within a sample step; ties to the one
  nearer x), then clamps to the limits. Carrying the line past the limits matters: a pointer
  beyond a limit would otherwise find a point half a turn back inside the window and jump
  there. The chart maps Γ to screen by a uniform scale and a shift, so nearest in Γ is nearest
  on screen and the projection stays Qt-free.
- **Matched line**: `positionSpan(track, x)` is the larger side of Γ's bounding box over
  [x, x + λ/2]; the widget compares it times its pixels per unit (at the current zoom) with
  12 px.
- **Widget** (`SmithChartWidget`): `SmithPathPart` gained `positionDraggable`, `lineName` and
  `positionSpan`; only the selected part's handles are drawn and hit (8 px). Press order: the
  selected part's handles (a hollow position handle takes the press and does nothing), then
  trace points (frequency selection, unchanged), then pan; a press that is released within the
  drag distance also selects the nearest part whose path or label is within 8 px (a slice of
  the main line only where no part is: the main line). Again on the same spot goes to the next
  part there. A click on empty chart keeps the selection. The widget takes click focus; Escape
  with no press under way and something selected clears the selection (and is taken from the
  view's Back shortcut only then). Tooltips: "Drag: C3 value", "Drag: C3 position along
  RG-213", "Drag: C3 value · Shift+drag: position", "Line is matched here: set the position on
  the Feed page". Test properties: `pathStarts`, `pathEnds`, `pathLabelPositions`,
  `valueHandle`, `positionHandle`, `positionHandleEnabled`, `pathHandleTip` (the old
  `pathHandlePositions` is gone).
- **Drag snapshot** (`SmithChartView::Drag`): on the first step the part id, handle, chain,
  Z before the part, frequency, reference Z0 and (for a position) the track. Every step starts
  from it; a value step that the part cannot reach keeps the last value, as before. Back within
  the drag distance of the press the chain is the snapshot exactly (PR 0), except for a position
  drag that has gone more than λ/4 from where it began: there the pointer is over the press
  point after a turn of the line, and the part stays where it is rather than snap back.
- **Rounding** (`model::roundedLength`, `roundedValue`, `roundedForDrag`): a drag writes a
  distance or a line or stub length to 0.01 ft (feet) or 0.001 m, a value to 4 significant
  digits, so a drag gives `35.02ft` rather than `35.02264943ft`. The view rounds the chain it
  previews, so the chart shows what the deck gets; the projection keeps following the exact
  distance, and a rounded distance is held within the limits (a neighbour typed finer than
  0.01 ft is never crossed). Typed values stay exact (#40/#41). Reading `18.06pF` back gives
  18.06 × 1e-12, a last bit from the rounded 1.806e-11; the chart then takes the deck's value.
- **Selection sync**: chart → `ResultsController::setFeedSelectedCallback` →
  `FeedChainEditor::select` (no echo); Escape in the Feed page's list clears it there and, by the
  page's selection callback, on the chart. MainWindow gained that one wiring call.
- **Tests**: core `testPartPositionDrag` (limits, tie rule both ways, track equal to the real
  chain's impedance before the part, continuity both ways on a 10-wavelength lossy RG-213 line,
  the λ/4 window, the matched span); smoke `feed chart interaction` (results group) for every
  §12.4 item; the #38/#40 drag tests now select the part first (by clicking its label). The
  smoke test checks a drag's written distance by value (within 0.05 ft of the pointer's
  target, two decimals), not by its text: the pointer lands on whole pixels, and a chart of
  another size (other fonts, as with Ubuntu's Qt 6.4.2) ends a hair either side of it.
- **CI**: `minimum-qt.yml` builds and runs ctest on ubuntu-24.04 with the system Qt 6.4.2.

## 17. PR D specifics

- **Style** (`ui/analysis/FeedPartStyle`): `partFamily(kind)`, `familyColor(family, palette)`
  (the light or dark set of §9, chosen by the lightness of the palette's Base),
  `familyPenStyle` (dashed for the series line), `familySwatch` (a filled square, two dashes for
  the series line) and `networkStripIcon`. The chart, the strip and the Feed page all use it.
- **Chart** (`SmithChartWidget`): `SmithPathPart` gained `color` and `style`. Each path, label
  and value handle is drawn in its family colour; parts 2.5 px, slices 1.5 px, the selected one
  1.5 px heavier inside a 6.5 px ring in the base colour, its label bold. A part whose path is
  12 px or more long on screen gets a 3.5 px arrowhead at its radio end. ANT and RADIO are a
  ring in the text colour with the word beside it, each placed away from the other end and
  kept inside the chart. RADIO is left out when the path stops short of the radio (a part that
  cannot be worked out): `setPath(parts, complete)`. Labels are placed by `labelRects`: beside
  the middle, then the thirds, of the part's path, above or below, right or left, taking the
  first box that is whole on the chart and clear of the labels placed before it (else the
  first). Hit testing uses the same boxes, so a label is clicked where it is drawn. Pointing
  at a part lights it with a halo in its colour; pointing at a slice lights every slice.
  `setHighlightedParts` lights the strip's hovered part. Neither halo goes into the exported
  image. Test properties: `pathColors`, `pathHighlightedParts`, `pathArrowCount`,
  `antMarker`, `radioMarker`.
- **Readout**: `setPartReadout` adds the selected part's line, `C4 · 45.6 − j71.6 Ω →
  16.1 − j47.8 Ω · loss 0.00 dB`: Z at its antenna side and its radio side from the path, and
  `powerLossDb(chainStepTwoPort(step), Z in)`. The readout's numbers round to zero without a
  sign (`0.00`, `+ j0.0`), so no `-0.00` and no `− j0.0`.
- **Strip** (`ui/analysis/NetworkStrip`): built from `analysis::networkRows`, so it is in the
  Feed page's order with its labels. Lengths are in the unit each is written in: slices in
  the main line's, a part's value in its own. Decisions while building:
  - No scroll bar, which would have made it two lines. The wheel scrolls it sideways, and
    ‹ › buttons at its ends show only while it overflows.
  - The content keeps its own width (`widgetResizable` off), so items never spread apart.
  - Chips are a small drawn `QAbstractButton`, not `QToolButton`. Under the main window's
    application style sheet a tool button reserved about 30 px beside its text. A chip is as
    wide as its swatch and bold text, so selecting one never moves the line. The selected chip
    is checked, framed in the text colour and bold.
  - Selection is kept by hand, not by an exclusive group, which cannot show none.
  - A slice label selects the main line. Left/Right on a focused chip select the neighbour;
    Escape clears the selection.
  - A chain equal in text and ids keeps its widgets. A rebuild deletes them later, since a
    click may be what led to it.
- **View** (`SmithChartView`): owns the strip under the chart and its toggle in the controls.
  The toggle was icon-only (three swatches; replaced by a text button "Parts" in §18), so the row of controls grows by about 40 px
  rather than 78 and a 430 px pane still fits it. It is shown only with a feed system and
  remembered as `results/smithNetworkStrip`. A strip click goes through the same `picked`
  path as a chart click, so the selection reaches the Feed page by id. The colours follow the
  chart's own palette through an event filter on its `PaletteChange`: the main window's
  application style sheet keeps a palette set on the view from passing down to the chart.
- **Export**: `exportedImage` adds one caption line under the chart with the strip's text,
  elided on the right to the image's width, only with a feed system.
- **Feed page**: each row has its family swatch; slices have the main line's, and ANTENNA and
  RADIO a blank one so the text stays aligned. The row's family is item data
  `Qt::UserRole + 1`.
- **Tests**: smoke `feed presentation` (results group) covers every §12.5 item: eleven
  parts on a 430 px pane with unique labels, colours on the light and dark sets, the
  contrast and trace-distance rule, end markers and arrows, the strip's order, accessible
  name, one line and scrolling, hover, click, Left/Right, keeping the last chip in view,
  selection from the page, Escape, the row swatches, the part readout line, no negative zero,
  the export caption, collapse remembered, and no strip without a feed system. The #38, #40
  and #43 smoke tests pass unchanged.

## 18. Polish specifics (alpha.7)

A first-time user's report on the Smith chart and Feed page (#45, #46 and ten more items).

- **Strip after a run** (root cause): `NetworkStrip::rebuild` added new chips to the content
  of a strip that was already visible. A child created under a visible parent stays hidden
  until it is shown, and a `QLayout` ignores hidden widgets, so the content's size hint was
  0 × 0; with `widgetResizable` off nothing re-sized it later, so the band kept its height and
  showed nothing. The first build worked only because the strip was not yet shown. Each new
  chip and arrow is now shown as it is added, and the content re-sizes itself on every
  `LayoutRequest`. The strip follows Run, Sweep, live re-runs, Feed page edits, Undo/Redo,
  another model and the frequency. With a feed system but no results it shows the parts
  (their values come from the chain, not the results), so it is never an empty band.
- **Spin boxes on Windows**: the main window's application style sheet gave
  `QAbstractSpinBox` padding. Any box rule makes `QStyleSheetStyle` lay out the spin box
  itself: the edit field becomes the contents less one right-hand button's width (16 px).
  The Windows 11 style puts Up and Down side by side (about 32 px), so the line edit covered
  the Up arrow and took its clicks; Down still worked. The sheet (now
  `workspaceStyleSheet` in `ui/WorkspaceDensity`) sets only `min-height` on spin boxes, which
  keeps the native sub-control rects. This applies to every spin box in the app.
- **Steps**: lengths and distances step 0.1 ft or 0.01 m (`feedLengthStep`); component
  values, Q and line impedances use Qt's adaptive decimal step (one digit below the leading
  one); losses 0.01 dB. A typed value is kept as typed.
- **Readout** (#45): `layoutChart` reserves room for the readout before sizing the chart:
  a column beside it or a band above it, whichever leaves the larger chart, sized from
  template lines (one per trace, one for a selected part when there is a path, at least
  five rows), so selecting or hovering never moves the chart. Lines too wide for the room
  wrap. Chart contents, grid labels and part labels are clipped to the plot rect, so the
  readout never covers a marker or arc and is never clipped itself.
- **ANT and RADIO** (#46): see §9.
- **Show at**: the plane combos (`addShowAtItems`) read "Show at: Antenna" and "Show at:
  Radio" with the tooltip "Antenna: the antenna's own impedance at its feedpoint. Radio: what
  the radio sees after the feed system (balun, feed line and matching parts)." Item data and
  the saved setting are unchanged. The Measured menu reads "Measured at the antenna
  (feedpoint)" and "Measured at the radio (through the feed line)", with a tooltip; the saved
  `measuredAtRadio` is unchanged.
- **Summary** (`KeyNumberStrip::setFeedEnds`): with a feed system, R, X and SWR are of the
  end chosen by Show at, labelled ("SWR at radio"), SWR bold; beside it in small text the
  other end ("antenna 32.8") and the chain loss when 1 dB or more. Min SWR is searched over
  that end's values. Without a feed system nothing changes.
- **Legend**: inside the plot, in a free corner clear of the readout and markers: each trace
  ("whole sweep at radio" / "at antenna", the measured file) with a sample in its colour, and
  "feed system at 14.000 MHz" with a path sample when a path is drawn.
- **Tooltips**: every path piece has one, e.g. "Feed line RG-213, 0–10 ft from the antenna
  (antenna → radio)", "SS2 Shorted stub RG-213 4 ft, at 10 ft (antenna → radio)".
- **Hint**: the first time a path is drawn a small closable note sits at the bottom of the
  plot: "The path shows how your feed system moves the antenna's impedance to the radio: ANT
  is the antenna, RADIO is what your radio sees. Select a part to drag it." Once shown it is
  remembered as `results/smithPathHintShown`; it is never in an exported image.
- **Hover both ways**: a path piece hovered on the chart lights its strip chip and its Feed
  page row (tinted, item data `Qt::UserRole + 2`); a hovered row or chip lights its arc. Hover
  goes through `ResultsController::setFeedHighlight` / `setFeedHoveredCallback` and never
  touches the selection or the Undo stack.
- **Parts**: the strip toggle is a checkable text button "Parts" with the tooltip "Show or
  hide the list of feed-system parts under the chart"; the controls still fit a 430 px pane.
- **Colours**: see §9.
- **Tests**: §12.6. Every #40–#44 smoke test passes unchanged except where they read the
  summary's SWR, which now spans two labels.

## 19. Shared measurement, ↑/↓ across places (last PR before alpha.7)

Measured-antenna matching (a frozen measured-through network, "Match against: Measured") is
deliberately not here: it is alpha.8 (§19.8).

### 19.1 One measurement for every frequency plot

The `.s1p` file was loaded only from the Smith chart's Measured ▾ but drawn on the SWR plots
too, where users did not know it was there and could not hide it. Now:

- `ResultState::measured` is a `MeasuredState` (`ui/analysis/MeasuredData.h`): the file
  (`MeasuredData`), `shown`, and the feed system recorded with it (`feedAtLoad`).
  `ResultsController` owns it; no chart does. Every change bumps `measuredVersion`, and
  `applyResultState` hands the state to each view as before.
- `MeasuredMenu` (`ui/analysis/MeasuredMenu`) is the one Measured ▾: Load…, Show (checkable),
  Measured at the antenna (feedpoint) / Measured at the radio (through the feed line), Info…,
  Remove. Its object names take a prefix: `smith…` on the Smith chart, `sweep…` in the sweep
  plots' heading (one control for the SWR and impedance plots, which are one view). Both
  call the same `MeasuredActions`, which `ResultsController` gives `ResultFullView`. The
  results column's thumbnail is a compact `SweepPlotsView` whose heading, and so its menu, is
  never shown.
- The impedance plot now draws the file's R (left axis, dash-dot) and X (right axis,
  dotted) within the model's frequencies, as the SWR plot draws its SWR.
- `SweepPlotWidget` gives the measured file its legend entries (`MeasuredLegend`, one per
  measured trace, each with its pen style): one on the SWR plot, the file name; two on the
  impedance plot, "<file> R" and "<file> X", each with the estimate suffix when it applies;
  "(hidden)" and faded when hidden. A click on any of them calls back to toggle Show; the
  series themselves have no entry of their own.
- File → Load Measurement… calls `ResultsController::chooseMeasured(window)`.
- Loading a file shows it (Show on), whatever the last one was.

### 19.2 Info…

`MeasuredInfoPopup`: a `Qt::Tool` frame, not modal, no permanent panel. `measuredInfoLines`
gives its lines: file name and folder, frequency range, samples and how many were dropped,
format (unit, RI/MA/DB) and file Z0 (`TouchstoneFile::frequencyUnit`/`format`), where it was
measured, and how it is shown (as measured; moved forward to the radio; moved to the antenna
as an estimate; "(hidden)"), plus the changed-feed-system warning. Each menu owns its pop-up;
it follows the state while its view is on screen and closes when the view is hidden
(`MeasuredMenu::hideEvent`) or the file is removed, as only the view on screen is kept up to
date.

### 19.3 The estimate label and the changed feed system

`measuredShownAs(state, planes)`: `moved` (measured at ≠ shown, with a chain), `estimate`
(measured at the radio, shown at the antenna) and `feedChanged` (an estimate, and
`feedChainFingerprint(planes.chain).hash` ≠ the recorded hash). With `estimate` the Smith
chart's trace gets `note` = "estimate: backed out through the current feed system" (legend
line and a readout line), the sweep legends and series names add it, and the sweep summary
and its tooltip say it. With `feedChanged` the readout adds `warning` ("feed system changed
since this file was loaded: the estimate includes parts that weren't there"), whose tooltip
(over the readout) points to Show at: Radio; the sweep legend entry's tooltip and the summary
tooltip carry it too. Nothing is blocked; the math is unchanged.

The fingerprint (`nec::feedChainFingerprint`) is the chain's canonical lines: the parts in
electrical order, ids cleared, the balun spelled as a match line among them
(`feedChainLines(…, orderedBalun = true)`), so equal chains (==) give equal lines; and
`feedChainHash`, 16 hex digits of FNV-1a 64 over the lines, each ended by `\n` (saved, so it
must never change). No chain has no lines. It is recorded at load, when "measured at"
changes, and, for a file remembered before this PR, when the model opens with the deck's
chain. `measuredFiles::rememberFeedSystem` saves `{file, hash, lines}` per model under
`results/measuredFeedSystem`; `feedSystem(model, file)` reads it back only for the same file.
Only the hash is compared in this PR; the lines are kept for alpha.8.

### 19.4 The readout's frequency

`analysis::measuredSampleNear(count, frequency(i), at, holes)`: the nearest sample by
bisection (a tie goes to the lower one), the gap At: − sample, and whether it **covers** At:.
Rule: At: is covered when it is inside [first, last] and no farther from the nearest sample
than half the smaller of the gaps between that sample and its neighbours in the original file
(a 1e-9 relative tolerance). The neighbours include the **holes**: the frequencies of the
file's samples that are not on the trace, dropped (`MeasuredData::droppedFrequenciesMHz`, from
`measuredImpedances`) or not moved through the feed system (`SmithTrace::holesMHz`). So any
At: nearer a dropped sample than a valid one reads "no measurement"; a file with nothing
dropped keeps the plain rule;
exactly on a sample is always covered, so a one-sample file covers its own frequency only. In
an even sweep every frequency in range is covered (the bracketing interval is the spacing).
Around a dropped sample nothing nearer it than a valid sample is covered, and across a sparse
stretch the middle is not, which is where
the readout would otherwise show a far-away sample as if it were At:. No interpolation.

The readout shows "file · measured 14.205 MHz · Δ +5 kHz" (Δ only when not zero;
`formatFrequencyDelta` rounds to whole hertz first, then Hz, kHz or MHz), or "file · no
measurement at 14.200 MHz" with no values and no diamond. "outside range" is worked out per
entry from its own frequency, the model's at At: and the measured sample's own, in the readout
and in `layoutChart`'s template lines (which also hold the note and warning lines).

### 19.5 Data fixes

- (a) `measuredImpedances(file, &dropped)` counts the samples with no finite impedance and
  marks the next kept one `gapBefore` (not the first kept one). `SmithPoint::breakBefore`
  and `PlotSeries::breaksBefore` break the Smith and sweep traces there; a sample the planes
  cannot move breaks them too. `drawLonePoints`, on the sweep plots and the Smith chart,
  splits each trace into its connected pieces and marks every piece of one point, so a
  sample alone between two dropped ones is drawn, on screen and in an exported image.
- (b) `analysis::finiteImpedance` guards `impedanceFromReflection` (Γ a hair from 1
  overflows) and `FeedPlanes::model`/`measured`, so no renderer is given inf or NaN.
- (c) "Measured at": loading a file, or replacing one, keeps the session's choice and saves
  it with the file; Remove forgets the file and sets the choice back to the antenna in the
  session as in the settings; reopening reads it back. Before, Remove forgot the saved value
  but kept the session's, so a file loaded next was "at the radio" now and "at the antenna"
  after reopening. `setPlanes` (Show at) no longer saves anything; `setMeasuredAt` saves.

### 19.6 ↑/↓ across places

`model::stepPart(chain, id, step)`: `movePart` (the swap within a place, unchanged) when it
can; otherwise the part moves to the neighbouring stop. Stops, from the antenna:
Feedpoint, each distance along the line a part occupies (only where a line of some length
holds it, `distance ≤ length`, plus the part's own), Radio; no line or no part along it makes
Feedpoint and Radio neighbours. It lands last at the new stop going ↑ and first going ↓
(inserted after the last, or before the first, part listed there; a stop with no parts keeps
its list position), taking the distance and its unit from the parts there. `canStepPart` is
false only for the first part at the feedpoint end (↑) and the last at the radio end (↓). The
Feed page calls them, refreshes the selected part's fields (At follows), and commits once
per press. Tooltips: "Move toward the antenna (set At to place it anywhere along the line)"
and "Move toward the radio (…)".

### 19.7 The selected-frequency caption

`SweepPlotWidget::selectedCaptionRect`: inside the plot area, 3 px under its top, beside the
cursor line (right of it, else left), clamped between the plot's sides, on a translucent
background; nothing when the plot is too narrow for it. Tick labels and axis titles are
outside the plot area and the legend above it, so it can overlap none of them at any size.
`selectedCaptionRect` and `legendRect` are widget properties for the test.

### 19.8 alpha.8: measured-antenna matching (not in this PR)

The saved lines are the network the file was measured through. alpha.8 will de-embed a file
measured at the radio through those lines rather than the current chain, and offer "Match
against: Measured" on the Smith chart, so tuning a network against a real antenna needs no
reload.

