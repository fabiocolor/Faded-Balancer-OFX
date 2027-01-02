# Faded Balancer Pro

[![Version](https://img.shields.io/badge/version-1.11.0-blue?style=flat-square)](https://github.com/fabiocolor/Faded-Balancer-OFX/releases)
[![Licence](https://img.shields.io/badge/licence-MIT-green?style=flat-square)](LICENSE)
[![Platform](https://img.shields.io/badge/platform-macOS%20%7C%20Windows%20%7C%20Linux-lightgrey?style=flat-square)](#install)

Free, open-source OFX plugin for restoring faded colour film scans, for DaVinci
Resolve, Nuke, Natron and other OFX hosts. Built for archives, educators and
small restoration projects.

Works in **DaVinci Resolve Free and Studio** (as well as Nuke, Natron, Phoenix,
DustBuster+ and other OFX hosts). Unlike
[Faded Balancer DCTL](https://github.com/fabiocolor/Faded-Balancer-DCTL),
which requires Resolve Studio, Faded Balancer Pro is an OpenFX plugin and is
where active development happens.

![Faded Balancer Pro 1.9.1](assets/documentation/demo-1.9.1.gif)

[Full-quality MP4 (1080p, 24 s)](assets/documentation/demo-1.9.1.mp4)

Colour film from the 1950s–1980s often loses its cyan (and sometimes yellow)
dye over time, leaving a pink or crimson cast. Faded Balancer Pro measures that
dye loss in optical density, pulls blacks, midtones and highlights back to
neutral, and leaves already-balanced prints alone.

Runs on the GPU (Apple Metal, NVIDIA CUDA, and OpenCL for AMD, Intel and
NVIDIA) with a CPU fallback. Every backend produces the same result, so renders
match across machines.

## What's in it

One plugin handles the whole pass:

- **Auto Balance:** park on a representative frame and click **Auto Balance**.
  Handles one- and two-channel dye fades, keeps white titles and night
  highlights clean, and skips prints that are already balanced.
- **Pick Neutral:** place **Neutral Position** over a known grey and click
  **Pick Neutral** to anchor the balance.
- **Shared Reel Memory:** give shots from the same print a shared **Reel** name
  so measurements pool across the reel for steady shot-to-shot balance, while
  protecting outlier shots like firelight or monochrome inserts.
- **Match One Colour:** refine a single material (skin tones, foliage, sky or a
  custom target), preview the mask with **Show Affected Colours**, and dial
  **Match Strength**.
- **Match a Reference Still:** load a PNG or JPEG still (a surviving restoration
  frame or a ColorChecker gamut guide, or connect the **Reference** input pin)
  and click **Match Whole Frame**.
- **Export LUT:** save the active balance and reference match as a 33×33×33
  `.cube` file.
- **Headless CLI (`faded-balancer`):** batch-analyze and render DPX (8/10/12/16-bit)
  and OpenEXR sequences without an OFX host, sharing the plugin's exact solver
  and GPU kernels (`--backend auto|opencl|cuda|metal|cpu`). See [CLI Guide](docs/CLI.md).
- **Before / After:** split-screen wipe directly in the viewer.

## Before / After

Archival film scans balanced in DaVinci Resolve Studio with one click of
**Auto Balance**.

![Before and after split wipes across three faded film scans](assets/documentation/before-after-wipes.jpg)

## Install

The installers are unsigned. I don't pay for an Apple Developer ID or a Windows
code-signing certificate, so the first time you'll get a warning. Full steps,
manual installs and uninstalling are in [macOS](docs/INSTALL_MACOS.md),
[Windows](docs/INSTALL_WINDOWS.md) and [Linux](docs/INSTALL_LINUX.md).

**macOS.** Download `FadedBalancerPro-<version>-macos.zip` from the
[releases page](https://github.com/fabiocolor/Faded-Balancer-OFX/releases),
unzip it and open the `.pkg`. macOS will block it the first time:

- macOS 15 and later: System Settings → Privacy & Security → **Open Anyway**.
- macOS 14 and earlier: right-click the `.pkg` → **Open** → **Open**.

Or clear the quarantine flag in Terminal:

```sh
xattr -dr com.apple.quarantine ~/Downloads/FadedBalancerPro-<version>-mac.pkg
```

**Windows.** Download `FadedBalancerPro-<version>-win64.zip`, extract it and
run the `.exe`. When SmartScreen appears, click **More info** → **Run anyway**.
If your antivirus blocks the installer, or you don't have administrator
rights, use the plugin bundle ZIP instead (see
[docs/INSTALL_WINDOWS.md](docs/INSTALL_WINDOWS.md)). A winget package
(`FabioColor.FadedBalancerPro`) is awaiting approval from Microsoft.

**Linux.**

```sh
tar -xzf FadedBalancerPro-<version>-linux-x86_64.tar.gz
cd FadedBalancerPro-<version>-linux-x86_64
./install.sh
```

For a user-only install without `sudo`, set
`OFX_INSTALL_DIR="$HOME/.local/share/OFX/Plugins"` and launch your host with
`OFX_PLUGIN_PATH="$OFX_INSTALL_DIR"`.

Restart your host afterwards. The plugin goes in the standard OFX folder:
`/Library/OFX/Plugins` (macOS), `C:\Program Files\Common Files\OFX\Plugins`
(Windows) or `/usr/OFX/Plugins` (Linux).

## Quick start

1. Add **Faded Balancer Pro** (under **Fabio Color**) to your clip:
   - **DaVinci Resolve:** drag it onto a node on the Color page, or add it in
     Fusion or Edit.
   - **Nuke / Natron:** Tab → "Faded Balancer Pro".
2. Park on a representative frame and click **Auto Balance**.
3. Check the result with **Before / After** and dial **Balance Strength** if
   needed.
4. If a known grey still carries a tint, place **Neutral Position** over it and
   click **Pick Neutral**.
5. Optionally refine one material under **Match One Colour**, match a colour
   still under **Match a Reference Still**, or save a `.cube` under **Export
   LUT**. Turn off **Before / After** and **Show Affected Colours** before
   rendering.

![Faded Balancer Pro in DaVinci Resolve Studio](assets/documentation/resolve-1.9-panel.png)

| Control group | Controls |
| --- | --- |
| Balance | Auto Balance, Analysis Status, Balance Strength, Before / After, Neutral Position, Pick Neutral, Reset Balance |
| Match One Colour | Target Preset, Find Colour Again, Action, Match Strength, Show Affected Colours |
| Match a Reference Still | Reference Still, Choose Still…, Still encoding, Match Whole Frame, Use Reference Match, Whole-Frame Strength, Reference Status |
| Reel Settings | Balance Mode (Auto / Current Shot / Whole Reel / Current Frame), Reel, Clear reel memory |
| Export LUT | New .cube file, Choose .cube…, Export LUT |

Guides: [Quick Start](docs/QUICK_START_TUTORIAL.md) ·
[Headless CLI](docs/CLI.md) ·
[Workflows](docs/WORKFLOWS.md) ·
[Parameter Reference](docs/PARAMETER_REFERENCE.md) ·
[Film Fading Background](docs/BACKGROUND_FILM_FADING.md) ·
[FAQ](docs/FAQ.md) ·
[Troubleshooting](docs/TROUBLESHOOTING.md)

## Limits & notes

- Already-balanced prints and monochrome footage are left untouched.
  Intentionally tinted scenes (blue night, sepia) look like a cast to Auto
  Balance—lower **Balance Strength**, bypass the plugin, or restore the tint in
  a grading node afterwards.
- When a dye layer has faded completely into scanner noise, recovering it brings
  up grain. Lower **Balance Strength** or follow with chroma denoising.
- OpenFX plugins load in both DaVinci Resolve Free and Studio; release testing
  so far has been in DaVinci Resolve Studio 21 (Windows and Linux CUDA on
  1.9.1; macOS Metal on 1.9.0) and DIAMANT-Film DustBuster+ 15 (CPU), with
  OpenCL and CPU support for Nuke, Natron, Phoenix and other OFX hosts. See
  [docs/VALIDATION.md](docs/VALIDATION.md). Premiere Pro and After Effects do
  not support OFX plugins.
- Release builds keep logging off by default. Set `OFX_PLUGIN_LOGFILE` before
  launching your host if you need a diagnostic log (see
  [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)).

## Build from source

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DENABLE_LOGGING_BY_DEFAULT=OFF -DBUILD_TESTING=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Platform build scripts (`build_unified_macos.sh`, `build_unified.ps1`) and
packaging steps are in [packaging/README.md](packaging/README.md).

## Other free film restoration tools

See all five [free film restoration tools](https://fabiocolor.github.io/experimental-film-restoration-ml/tools/) for how these fit together on a scan (gate weave, flicker, single-frame dust and faded colour).

## Support

Faded Balancer Pro is free and open source. Developing it is not free, though:
inference, AI subscriptions and compute all cost money. If it is useful to you,
you can support the work on [Ko-fi](https://ko-fi.com/fabiocolor) or
[PayPal](https://paypal.me/fabiocolor). Any help is welcome, and thank you. Bug
reports, test footage and results from other OFX hosts are always welcome.

- [GitHub Issues](https://github.com/fabiocolor/Faded-Balancer-OFX/issues)
- [GitHub Discussions](https://github.com/fabiocolor/Faded-Balancer-OFX/discussions)

## Licence

- **Source code:** MIT ([LICENSE](LICENSE))
- **OpenFX headers** in `include/` and `lib/`: BSD 3-Clause
- **stb_image** in `deps/stb/`: Public Domain / MIT
