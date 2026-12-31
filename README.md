# NEC Workbench

NEC Workbench is a cross-platform Qt 6 desktop application for building,
checking, running, and optimizing NEC antenna models. It comes with two solvers, each
run as a separate program: `nec2c`, the default, and OpenNEC. It can also use your own
build of either (such as an OpenNEC built with BLAS) or 4nec2 NEC2dXS.

**[Website](https://necworkbench.fizhoo.com)** ·
**[User guide](docs/user-guide.md)** ·
**[Latest release](https://github.com/fizhoo/NEC-Workbench/releases/latest)** ·
**[Report a bug or ask for a feature](https://github.com/fizhoo/NEC-Workbench/issues)**

![NEC Workbench matching N0KTB's 80–6 m OCF fence sloper on 20 m: Show at: Radio at 14.200 MHz, a 4:1 balun and 100 ft of RG-8X with an open RG-8X stub 8.52 ft long at 16 ft, bringing the SWR at the radio from 2.718 to 1.025 with 1.44 dB chain loss. The dash-dot trace is the real antenna as measured today, without the stub (about 2.9 at the radio at 14.2 MHz): a measured file isn't moved through parts added later.](docs/images/hero-smith-match.png)

*The fence sloper example matched with one stub (SWR at radio 2.718 → 1.025). The dash-dot
trace is N0KTB's measurement of the real antenna as it is today, without the stub; matching
the measured antenna itself comes in Alpha 8.*

## Highlights

- Edit wires, sources, loads and every NEC card in tables, in 2D and 3D views, or as the raw
  deck; all three stay in step, and unsupported cards are kept as written
- `SY` variables become sliders: drag one and the antenna moves, with a live solve at the
  selected frequency
- SWR, impedance, 2D and 3D radiation patterns, and currents on the antenna, with another
  run drawn dashed behind for comparison (**Compare with run…**)
- **[Smith chart](docs/user-guide.md#smith-chart)**: the sweep at the antenna or at the radio, and
  the feed system's path between them part by part, with a band filter, zoom and pan
- **Feed system**: a balun, a lossy feed line (RG-58, RG-8X, RG-213, LMR, window line or
  your own) and matching parts, with the SWR at both ends and the chain loss
- **Drag-to-match**: place L, C, R, transformers, series lines and stubs anywhere along the
  line, then drag their value or position on the Smith chart and watch the SWR at the radio
  ([walkthrough](docs/user-guide.md#matching-on-the-smith-chart))
- **Measured overlay**: your analyzer's `.s1p` on the Smith chart and the SWR and impedance
  plots, measured at the antenna or at the radio
- Optimizer: parameter sweep, adaptive search, Nelder–Mead and Differential Evolution
  over SWR, impedance, gain, F/B and F/R goals, with candidate review before applying
- Model checks, Average Gain Test and segmentation convergence
- nec2c and OpenNEC bundled; Windows and Linux packages with nothing else to install

NEC Workbench preserves unsupported or unknown source lines rather than silently
discarding them. See the [card support matrix](docs/nec-card-support.md) for the
difference between preserved, understood, structured, and graphically rendered
cards.

## Documentation

- [User Guide](docs/user-guide.md) — normal modeling, analysis, results, [Smith chart](docs/user-guide.md#smith-chart), and optimization workflows
- [Architecture](docs/architecture.md) — source, model, solver, result, and UI boundaries
- [NEC Card Support](docs/nec-card-support.md) — support level by NEC mnemonic
- [NEC Validation Reference](docs/nec-validation-reference.md) — backend profiles, checks, and audit boundaries
- [Roadmap](docs/roadmap.md) — current priorities and longer-term direction

Most individual controls also provide tooltips in the application.

## Examples

The [examples](examples) folder contains ready-to-run decks and a sample measurement, also shipped in both packages
(**File → Open Example…** starts there; each opens as an untitled copy, so save it to a
folder of your own to keep your changes), including:

- `2m-3-element-yagi.nec` — free-space Yagi with a direct 50 Ω feed; directional
  results, F/B optimization, and element current phase
- `40m-vertical-elevated-radials.nec` — quarter-wave vertical over average real ground
  with drooping radials; takeoff angle and currents at a multi-wire junction
- `40m-phased-vertical-array.nec` — two verticals fed in quadrature over perfect
  ground; multiple sources, a cardioid pattern, and the animated currents view
- `40m-symbolic-dipole.nec` — a first model built from `SY` variables, with sliders
- `40m-inverted-v.nec` — a dipole with drooping legs from one support
- `20m-dipole-with-feedline.nec` — the impedance at the radio end of 50 ft of coax (`TL`)
- `20m-moxon-rectangle.nec` — a two-element beam with a direct 50 Ω feed; a good one to
  optimize
- `80-40m-trap-dipole.nec` — one dipole for two bands with parallel L-C traps (`LD 1`)
- `20m-loaded-mobile-whip.nec` and `20m-whip-with-l-network.nec` — a short base-loaded
  whip with coil and wire loss, then matched to 50 Ω with an L-network (`NT`)
- `80-6 ocfd.nec` — an 80–6 m off-center-fed dipole, flat at 35 ft over real ground
- `80-6 ocfd fence sloper.nec` — N0KTB's real installation of that antenna, hung in the
  trees, sloping down, ends tied off at a wooden fence, with its real feed system (4:1
  balun, 100 ft of RG-8X); the
  [matching walkthrough](docs/user-guide.md#matching-on-the-smith-chart) uses it on 20 m
- `80-6 ocfd measured.s1p` — N0KTB's analyzer measurement of the fence sloper, taken at the
  radio end of its feed system (**Measured ▾ → Load…**; see
  [Comparing with an analyzer measurement](docs/user-guide.md#comparing-with-an-analyzer-measurement))
- the `geometry-*` decks — generated `GM`/`GR`/`GX` geometry

## Build

Requirements:

- CMake 3.21 or newer
- A C++20 compiler
- Qt 6.4 or newer with Widgets

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Without `-DCMAKE_BUILD_TYPE`, single-configuration builds default to `RelWithDebInfo`
(optimized, with debug symbols). Pass `-DCMAKE_BUILD_TYPE=Debug` for an unoptimized
build.

Core-only builds do not require Qt:

```sh
cmake -S . -B build -DNECWB_BUILD_GUI=OFF
cmake --build build
ctest --test-dir build --output-on-failure
```

## Install

Download the package for your system from the repository's **Releases** page. The
current release is `0.1.0-alpha.7`. There is nothing else to install: each package
contains the Qt runtime, the examples and two engines built from pinned upstream commits
in `packaging/engines`: `nec2c` 1.3.3, the default, and OpenNEC 2.5.1 (`onec`), built with
its own matrix code (no BLAS, no OpenMP), so it needs nothing else either.
`THIRD_PARTY_LICENSES.txt` in each package covers nec2c, OpenNEC (MIT), Qt (LGPL-3.0, with
where to get its source) and every other bundled library. Each release also carries the
corresponding nec2c and OpenNEC sources, each of which rebuilds offline (see `BUILDING.txt`
in it), and `SHA256SUMS.txt`.

Package names carry the version, such as `NEC-Workbench-0.1.0-alpha.7-windows-x64.zip`
and `NEC-Workbench-0.1.0-alpha.7-x86_64.AppImage`.
To check a download against `SHA256SUMS.txt`: on Windows,
`certutil -hashfile NEC-Workbench-<version>-windows-x64.zip SHA256`, and compare with its
line; on Linux, `sha256sum -c --ignore-missing SHA256SUMS.txt` in the download folder.

- **Windows:** extract `NEC-Workbench-<version>-windows-x64.zip` and run `nec-workbench.exe`;
  the Visual C++ runtime it needs is included. Keep
  the extracted files together: the DLLs and folders beside the executable are needed,
  nec2c and onec are in `solvers/`, the examples are in `examples/`, and the user guide is in
  `doc/`.

  **First launch:** NEC Workbench isn't digitally signed yet, so Windows SmartScreen may
  show "Windows protected your PC". Click **More info**, then **Run anyway**. Windows
  usually asks only the first time.
- **Linux:** make `NEC-Workbench-<version>-x86_64.AppImage` executable and run it:

  ```sh
  chmod +x NEC-Workbench-0.1.0-alpha.7-x86_64.AppImage
  ./NEC-Workbench-0.1.0-alpha.7-x86_64.AppImage
  ```

  Without FUSE, run it with `--appimage-extract-and-run`.

  Everything is inside the AppImage, including nec2c, OpenNEC, the examples and the user
  guide: use **File → Open Example…** (also on the start panel) and **Help → User Guide**.

  **First launch:** the AppImage must be made executable before it runs (the `chmod +x`
  above, or in your file manager: right-click → **Properties** → **Permissions** → **Allow
  executing file as program**). Double-clicking it without that makes the file manager
  treat it as a disk image: it may ask for your password to set up a loop device, and the
  program still doesn't start. Cancel that prompt and make the file executable instead.

The engine list beside Run offers **nec2c 1.3.3 (bundled)**, the default, and
**OpenNEC 2.5.1 (bundled)**. To use your own build instead, for example an OpenNEC built
with BLAS and OpenMP for large models, choose **Configure…** in the engine list, pick the
engine and browse to its executable; Workbench labels it by its own `--version`. See the
user guide's [Calculation Engine](docs/user-guide.md#calculation-engine) section.

## Build Artifacts

Packaging workflows run for `main`, `release/**` and other selected branches, pull
requests, and manual dispatch. Download artifacts from a successful run on the
repository's **Actions** page: `NEC-Workbench-Linux-x86_64` and
`NEC-Workbench-Windows-x64`, each with the package and the nec2c and OpenNEC source
archives.

Pushing a `v<version>` tag that matches the CMake version builds both packages from the
tag, runs their startup and package checks, compares each engine inside the Windows
package with the one inside the Linux package and OpenNEC with nec2c, and publishes the
GitHub release with both packages, the nec2c and OpenNEC source archives and
`SHA256SUMS.txt`, using
`docs/release-notes/<tag>.md` as its notes. Nothing is published if a build, check or
comparison fails.

## Design Boundary

`necwb_core` has no Qt dependency. Parsing, source preservation, semantic model
conversion, solver input generation, result parsing, validation, and optimization
logic remain separate from the Qt Widgets interface so they can be tested and
reused independently.

## Acknowledgements

NEC Workbench is the program you work in; the antenna calculations come from NEC-2
engines that run beside it.

- [OpenNEC](https://github.com/maurymarkowitz/OpenNEC) by Maury Markowitz, a great,
  modern NEC-2 engine. It is bundled with NEC Workbench. Check it out.
- [nec2c](https://github.com/KJ7LNW/nec2c), the C translation of NEC-2 by Neoklis
  Kyriazis (5B4AZ), the default engine.
- NEC-2 itself, written by G. J. Burke and A. J. Poggio at Lawrence Livermore National
  Laboratory.

## License

NEC Workbench is free software licensed under the
[GNU General Public License version 3 or later](LICENSE).
