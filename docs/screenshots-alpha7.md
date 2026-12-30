# Screenshots for v0.1.0-alpha.7

Every screenshot the README, the user guide and the website need for Alpha 7. The pages
already point at these file names. Until a file exists, GitHub shows a broken image there,
and `site/build.py` prints a warning naming each missing one.

## For every shot

- **Windows 11, light theme**, display scaling **100%**, so one screen pixel is one
  image pixel. Default font, **View → Workspace Density → Standard**.
- Size the main window to the **window size** given, with any window-sizing tool or by
  dragging, then capture **the window only** (Win+Shift+S → Window, or Alt+PrtScn). For a
  crop, take the window shot first, then cut out the region at the exact size given.
- No personal paths in the title bar or status bar: open the examples with **File → Open
  Example…**, so the title reads *… (example)*.
- Engine **nec2c 1.3.3 (bundled)**. Z0 50 Ω.
- Guide and README images are **PNG** in `docs/images/`. Website images are **WebP** in
  `site/assets/img/`, made from a PNG with
  `cwebp -q 82 shot.png -o site/assets/img/<name>.webp` (add `-resize <w> <h>` where the
  site size differs).

## The matching setup (shots 1–5)

Shots 1–5 all use this state. It is the guide's
[Matching on the Smith chart](user-guide.md#matching-on-the-smith-chart) walkthrough, steps
1–6:

1. **File → Open Example…** → `80-6 ocfd.nec`, **Run** (`F5`).
2. **At:** 14.250 MHz.
3. **Feed** page: **+** → **Balun** (4:1, loss 0); **Line** RG-8X, **Length** 100 ft.
4. Select **B1**, **+** → **Open stub**; **At** Along line, **Distance** 18 ft, **Line**
   RG-8X, **Length** 6.2 ft. The results column reads about **SWR at radio 1.01**.
5. Smith chart: **Show at: Radio**, range **20 m**, SWR circle **2**, **Parts** on.
6. For shots 1 and 5 only: **Measured ▾ → Load…** `examples/80-6 ocfd measured.s1p`, then
   **Measured ▾ → Measured at the radio (through the feed line)**. Leave it shown.

## Shots

| # | File | Used in | Size | Set up | Must be visible |
|---|---|---|---|---|---|
| 1 | `docs/images/hero-smith-match.png` | README (top, hero) | window **1600 × 1000** | The matching setup, steps 1–6. Smith chart in the center (MORE VIEWS → Smith chart); the Feed page in the properties pane; **OS2** selected. | The ANT → B1 → coax → OS2 → RADIO path ending near the chart's center, with OS2's two handles; the measured trace (dash-dot) and its diamond; the legend; the readout with the OS2 line and **Chain loss**; the parts strip under the chart; the results column with **SWR at radio 1.01** and the small antenna SWR and chain loss beside it; the Feed page's network list. |
| 2 | `site/assets/img/smith-match.webp` | Website, "Match it on the Smith chart" (large shot) | **1600 × 1000** | The same image as shot 1: `cwebp -q 82 docs/images/hero-smith-match.png -o site/assets/img/smith-match.webp`. | As shot 1. The caption under it on the site says SWR at radio 1.92 → 1.01, chain loss 1.44 → 1.23 dB, open stub 6.2 ft at 18 ft. |
| 3 | `docs/images/guide-feed-page.png` | User guide, Matching walkthrough step 3 | crop **460 × 640** of the left column (window 1600 × 1000) | The matching setup, steps 1–5, without the measurement. **Feed** selected in the model tree; **OS2** selected in the Network list. | The tree's Feed row ("4:1 · 100 ft RG-8X" or similar); the Line and Length fields; the Network list ANTENNA, B1 Balun 4:1, the RG-8X slices 0–18 ft and 18–100 ft, OS2 Open stub at 18 ft, RADIO; OS2's fields (At Along line, Distance 18 ft, Line RG-8X, Length 6.2 ft). Widen the column with **⇔** if a field is cut. |
| 4 | `site/assets/img/feed-system.webp` | Website, "Feed systems, with the loss" | **460 × 640** | The same image as shot 3: `cwebp -q 82 docs/images/guide-feed-page.png -o site/assets/img/feed-system.webp`. | As shot 3. |
| 5 | `docs/images/guide-smith-drag.png` | User guide, Matching walkthrough step 6 | crop **1100 × 800** of the center view (window 1600 × 1000) | The matching setup, steps 1–5, without the measurement. Point at OS2's **square** handle so its tooltip shows, then capture (a delayed capture, Win+Shift+S after a few seconds, or Snipping Tool's timer). | The Smith chart at **Show at: Radio** with OS2 selected, drawn heavier with its circle and square handles; the handle tooltip; the readout's OS2 line (`OS2 · … Ω → … Ω · loss … dB`) and **Chain loss**; the **Show at**, range, SWR circle, **Parts** and **Measured ▾** controls; the parts strip. |
| 6 | `docs/images/guide-measured-swr.png` | User guide, "Comparing with an analyzer measurement" step 4 | crop **1100 × 700** of the center view (window 1600 × 1000) | Example `80-6 ocfd.nec`, run; Feed: balun 4:1 and 100 ft RG-8X, **no stub**; the measured file loaded, **Measured at the radio**; open the **SWR** plot from the results column, **Show at: Radio**. **At:** 14.250 MHz. | The model's SWR at the radio (solid) and the measured SWR (dash-dot) across 3–50 MHz; the legend with the file's entry; the selected-frequency marker; the summary line. |
| 7 | `site/assets/img/measured-overlay.webp` | Website, "Your analyzer's measurement on top" | **780 × 520** | Shot 6, resized: `cwebp -q 82 -resize 780 520 docs/images/guide-measured-swr.png -o site/assets/img/measured-overlay.webp` (or take shot 6 at 1170 × 780 for a clean 1.5× reduction). | As shot 6, still readable at 780 px wide. |
| 8 | `site/assets/img/smartscreen.webp` | Website, Download → Windows note | crop **600 × 560** | On a Windows PC that hasn't run it before, extract the Alpha 7 ZIP and double-click `nec-workbench.exe`. When "Windows protected your PC" appears, click **More info**. | The blue SmartScreen window after **More info**: "Windows protected your PC", App: nec-workbench.exe, Publisher: Unknown publisher, and the **Run anyway** and **Don't run** buttons. Centre the crop on the dialog. |
| 9 | `site/assets/img/workbench.webp` | Website hero (retake) | window **1600 × 1000** | Example `2m-3-element-yagi.nec`, run; **At:** 145.200 MHz; geometry in the center with **Top** as the main view and **Currents** on; the bottom panel collapsed. | As the current shot, now with the **Feed** row in the model tree and **Compare** / **Compare with run…** in the results column. The site caption gives Z 51.85 − j0.14 Ω, SWR 1.04, gain 7.37 dBi, F/B 18.1 dB: check the new shot still reads those, or tell me the new numbers. |
| 10 | `site/assets/img/og.jpg` | Link preview (Open Graph) on every page | **1200 × 750** | Shot 9, resized: `magick site/assets/img/workbench.webp -resize 1200x750 -quality 85 site/assets/img/og.jpg`. | As shot 9. |
| 11 | `site/assets/img/variables.webp` | Website, "Tune with sliders" (retake) | crop **460 × 500** of the left column | As shot 9: the model tree and the six variable sliders. | The tree with its **Feed** row, the **VARIABLES** header with **Live**, and all six sliders. |

## Kept as they are

These are still accurate for Alpha 7 and need no new shot:

- `site/assets/img/geometry-3d.webp` (780 × 500): the Yagi's 3D view coloured by current.
- `site/assets/img/pattern-3d.webp` (780 × 560): the 3D pattern.
- `site/assets/img/performance.webp` (780 × 720): Directional vs Frequency.
- `site/assets/img/optimizer.webp` (1600 × 1000) and `optimizer-compare.webp` (1200 × 458):
  the optimizer window and its candidate comparison.
- `site/assets/img/icon.svg`.

## Checking

After adding the files, rebuild the site and make sure no image is reported missing:

```sh
python3 site/build.py --repo . --version 0.1.0-alpha.7 --out /tmp/necwb-site
```
