# Screenshots for v0.1.0-alpha.7

Every screenshot the README, the user guide and the website use for Alpha 7, as they were
taken, so a retake reproduces them. The sizes are the real image sizes; the site
template's `width` and `height` match them. If a retake comes out at another size, change
the template to match rather than resizing the image. `site/build.py` warns about any image
a page shows that isn't there.

## For every shot

- **Windows 11, light theme**, display scaling **100%**, so one screen pixel is one
  image pixel. Default font, **View → Workspace Density → Standard**.
- **Engine: OpenNEC 2.5.1 (bundled)**, chosen in the list beside Run. nec2c gives the same
  numbers to the digits the shots show (antenna SWR 14.954 instead of 14.955).
- Capture **the window only** (Win+Shift+S → Window, or Alt+PrtScn), then cut out a crop
  where one is listed. Z0 50 Ω.
- Guide and README images are **PNG** in `docs/images/`. Website images are **WebP** in
  `site/assets/img/`, made from a PNG with `cwebp -q 82 shot.png -o site/assets/img/<name>.webp`.

## The matching setup (shots 1–5)

This is the guide's [Matching on the Smith chart](user-guide.md#matching-on-the-smith-chart)
walkthrough:

1. **File → Open Example…** → `80-6 ocfd fence sloper.nec`, **Run** (`F5`). It sweeps
   3.5–54 MHz in 0.1 MHz steps (506 points), so there is no 14.250.
2. **At:** **14.200 MHz**.
3. The deck already has the feed system: **Line** RG-8X, **Length** 100 ft, **B1** Balun 4:1
   at the feedpoint.
4. Select **B1**, **+** → **Open stub**; **At** Along line, **Distance** 16 ft, **Line**
   RG-8X (a new stub starts as RG-213), **Length** 8.52 ft.
5. Smith chart (MORE VIEWS → Smith chart): **Show at: Radio**, range **20 m**, **SWR 2.0
   circle**, **Parts** on. **OS2** selected.
6. For shot 1 only: **Measured ▾ → Load…** `examples/80-6 ocfd measured.s1p`, then
   **Measured ▾ → Measured at the radio (through the feed line)**. Leave it shown.

The numbers then read: SWR at radio **1.025**, antenna **14.955**, chain loss **1.44 dB**,
R 48.781 Ω, X 0.116 Ω at the radio. Without the stub: SWR at radio 2.718, chain loss 2.01 dB.

## Shots

| # | File | Used in | Size | Set up | Must be visible |
|---|---|---|---|---|---|
| 1 | `docs/images/hero-smith-match.png` | README (hero) | **1600 × 857**, the whole window | The matching setup, steps 1–6; the model saved as a copy (the title bar reads `80-6-ocfd-fence-sloper.nec*`). | The path ANT → B1 → coax → OS2 → RADIO ending at the chart's center, with OS2's handles; the measured trace (dash-dot) with its diamond and legend entry; the readout with the measured line ("measured 14.183 MHz · Δ +16.69 kHz", SWR 2.87), the OS2 line and **Chain loss**; the parts strip `ANT → B1 4:1 → 16 ft → OS2 8.52 ft → 84 ft → RADIO`; the results column (**SWR at radio 1.025**, antenna 14.955, chain loss 1.44 dB) and its SWR thumbnail with the measured file; the Feed page with OS2's fields. |
| 2 | `site/assets/img/smith-match.webp` | Website, "Match it on the Smith chart" | **1600 × 857** | Shot 1: `cwebp -q 82 docs/images/hero-smith-match.png -o site/assets/img/smith-match.webp`. | As shot 1. The caption under it gives SWR at radio 2.718 → 1.025, chain loss 2.01 → 1.44 dB, open stub 8.52 ft at 16 ft, and says the measured trace is the antenna without the stub. |
| 3 | `docs/images/guide-feed-page.png` | User guide, Matching walkthrough step 5 | **460 × 772**, crop of the left column | The matching setup, steps 1–5. | The model tree (Ground Sommerfeld, Feed "4:1 · 100 ft RG-8X · 1-part match along the line"); Line RG-8X, Length 100.000 ft; the Network list ANTENNA, B1 Balun 4:1 · Feedpoint, RG-8X 16 ft · 0–16 ft, OS2 Open stub 8.52 ft RG-8X · at 16 ft, RG-8X 84 ft · 16–100 ft, RADIO; OS2's fields (At Along line, Distance 16.000 ft, "84 ft from the radio", Line RG-8X, Length 8.520 ft). |
| 4 | `site/assets/img/feed-system.webp` | Website, "Feed systems, with the loss" | **460 × 772** | Shot 3: `cwebp -q 82 docs/images/guide-feed-page.png -o site/assets/img/feed-system.webp`. | As shot 3. |
| 5 | `docs/images/guide-smith-drag.png` | User guide, Matching walkthrough step 5 | **1095 × 911**, crop of the center view | The matching setup, steps 1–5, without the measurement. Point at OS2's **square** handle so its tooltip shows, then take a delayed capture. | The controls (Show at: Radio, 20 m, Fit, SWR 2.0 circle, Measured, Parts); OS2 drawn heavier with its square and circle handles; the tooltip "Drag: OS2 position along RG-8X"; the readout (14.200 MHz, 48.8 + j0.1 Ω, SWR 1.03, Chain loss 1.44 dB, the OS2 line); the parts strip. |
| 6 | `docs/images/guide-measured-swr.png` | User guide, "Comparing with an analyzer measurement" step 4 | **1094 × 902**, crop of the center view | Steps 1–3 of the matching setup, **no stub**; the measured file loaded and **Measured at the radio**; the SWR plot from the results column (**SWR and impedance vs frequency**), **Show at: Radio**, **SWR scale: Logarithmic**, **At:** 14.200 MHz. | Both plots, Resistance and Reactance at the Radio and SWR at radio, across 3.5–54 MHz: the model with markers, the measured file dash-dot, the legend entries "80-6 ocfd measured.s1p R", "… X" and the SWR one; the "Selected 14.200 MHz" line; the summary naming the model, run and OpenNEC 2.5.1. |
| 7 | `site/assets/img/measured-overlay.webp` | Website, "Your analyzer's measurement on top" | **780 × 579** | From shot 6's setup, scaled to 780 px wide and cropped to 780 × 579 (`cwebp -q 82 -resize 780 0` gives 780 × 643 from shot 6; crop the rest). | As shot 6, still readable at 780 px wide. |
| 8 | `site/assets/img/smartscreen.webp` | Website, Download → Windows note | **528 × 502** | On a Windows PC that hasn't run this version before, extract the ZIP and double-click `nec-workbench.exe`; on "Windows protected your PC" click **More info**. | The SmartScreen window after **More info**: "Windows protected your PC", the app name, Publisher: Unknown publisher, **Run anyway** and **Don't run**. |
| 9 | `site/assets/img/workbench.webp` | Website hero | **1600 × 861**, the whole window | Example `2m-3-element-yagi.nec` opened from **File → Open Example…** (title "2m-3-element-yagi (example)"), run; **At:** 145.200 MHz; geometry in the center with **Top** as the main view, **Units ft**, **Currents** on; bottom panel collapsed. | The model tree with **Feed: none**, the six variable sliders, the wires colored by current, and the results column (R 51.852 Ω, X −0.139 Ω, SWR 1.037, Gain 7.370 dBi, F/B 18.080 dB) with **Compare** / **Compare with run…**. The site caption gives Z 51.85 − j0.14 Ω, SWR 1.04, gain 7.37 dBi, F/B 18.1 dB. |
| 10 | `site/assets/img/og.jpg` | Link preview (Open Graph) on every page | **1200 × 750** | Made from shot 9. | As shot 9. |
| 11 | `site/assets/img/variables.webp` | Website, "Tune with sliders" | **460 × 510**, crop of the left column | As shot 9. | The tree with its **Feed** row, the **VARIABLES** header with **Live**, and all six sliders. |

## Guide figures drawn from captures

The Smith Chart section's two figures were taken on Linux (Qt's Fusion style, Open Sans,
nec2c 1.3.3), so their controls look a little different from the Windows shots; the chart
itself is drawn the same way. To retake them:

1. The matching setup, steps 1–5, but with the stub left at **3 ft** (SWR at radio 2.197).
2. Range **Custom…**, 13.7 to 14.7 MHz, then **Fit** until the whole chart shows. The results
   column collapsed (`Ctrl+Shift+R`).

| File | Size | Set up | Added afterward |
|---|---|---|---|
| `docs/images/guide-smith-overview.png` | 1135 × 808, crop of the center view | **Show at: Radio**; the measured file loaded and **Measured at the radio**; **OS2** selected | Callouts 1–9, matching the numbered list under the figure |
| `docs/images/guide-smith-planes.png` | 1460 × 772, two 720 × 728 crops of the chart | No measurement, nothing selected; one shot at each **Show at** | The heading over each |

The legend swatches in `docs/images/smith/` are SVG drawings that use the light theme's colors
and pens from `FeedPartStyle.cpp` and `SmithChartWidget.cpp`. Change them when those change.

## Kept from earlier releases

Still accurate for Alpha 7:

- `site/assets/img/geometry-3d.webp` (780 × 500): the Yagi's 3D view colored by current.
- `site/assets/img/pattern-3d.webp` (780 × 560): the 3D pattern.
- `site/assets/img/performance.webp` (780 × 720): Directional vs Frequency.
- `site/assets/img/optimizer.webp` (1600 × 1000) and `optimizer-compare.webp` (1200 × 458):
  the optimizer window and its candidate comparison.
- `site/assets/img/icon.svg`.

## Checking

After a retake, rebuild the site and make sure no image is reported missing:

```sh
python3 site/build.py --repo . --version 0.1.0-alpha.7 --out /tmp/necwb-site
```
