# Faded Balancer Pro

[![Version](https://img.shields.io/badge/version-1.9.1-blue?style=flat-square)](https://github.com/fabiocolor/Faded-Balancer-OFX/releases)
[![Licence](https://img.shields.io/badge/licence-MIT-green?style=flat-square)](LICENSE)
[![Platform](https://img.shields.io/badge/platform-macOS%20%7C%20Windows%20%7C%20Linux-lightgrey?style=flat-square)](#install)

Free, open-source OFX plugin for correcting chromogenic dye fading in scanned
colour film. Works in DaVinci Resolve, Nuke, Natron and other OFX hosts.

![Faded Balancer Pro 1.9 in DaVinci Resolve](assets/documentation/demo-1.9.gif)

[Full-quality MP4 (1080p, 29 s)](assets/documentation/demo-1.9.mp4)

Colour film from the 1950s–1980s often loses its cyan (and sometimes yellow)
dye over time, leaving a pink or crimson cast. Faded Balancer Pro measures that
dye loss directly in optical density, brings blacks, midtones and highlights
back to neutral, and leaves already-balanced prints alone. From there you can
anchor a grey with a neutral pick, refine a single material like skin or
foliage, match a surviving colour still, and export a 3D `.cube` LUT.

Runs on the GPU (Apple Metal, NVIDIA CUDA, and OpenCL) with a CPU fallback.
Every backend shares the same math, so renders match across systems.

## Features

- **Auto Balance:** park on a representative frame and press **Auto Balance**.
  Ignores letterbox bars and clipped overscan edges, handles one- and
  two-channel fades, keeps white titles and night highlights clean, and skips
  prints that are already balanced.
- **Pick Neutral:** place **Neutral Position** over a known grey and press
  **Pick Neutral** to anchor the balance.
- **Shared Reel Memory:** give shots from the same reel a shared **Reel** name
  so measurements pool across the reel for consistent shot-to-shot balance,
  while protecting outlier shots (firelight, monochrome inserts).
- **Match One Colour:** target a preset (skin tones, foliage, sky) or a custom
  colour, inspect affected pixels with **Show Affected Colours**, and dial
  **Match Strength**.
- **Match a Reference Still:** load a PNG or JPEG reference (or connect the
  **Reference** input pin) and press **Match Whole Frame** to align colour to a
  surviving copy without over-stretching faded grain.
- **Export LUT:** save the active balance and reference match as a 33×33×33
  `.cube` file.
- **Before / After:** split-screen wipe directly in the viewer.

## Examples

Archival film scans balanced in DaVinci Resolve Studio with one click of
**Auto Balance**.

**Before / After split wipes.** Night exterior with red siren, bright magenta
1976 print, and heavy red-faded letterboxed 4:3 print.

![Before and after split wipes across three faded film scans](assets/documentation/before-after-wipes.jpg)

**One-click Auto Balance (Windows CUDA).** Full-frame faded scans balanced live
with the RGB parade snapping into alignment.

![One-click Auto Balance in DaVinci Resolve on Windows CUDA](assets/documentation/auto-balance-cuda.gif)

[Full-quality MP4 (1080p, 13 s)](assets/documentation/auto-balance-cuda.mp4)

> **v1.9.1** keeps white titles over faded footage neutral and prevents
> reference matching from amplifying grain on near-empty colour channels.
> [Release notes](docs/RELEASE_v1.9.1.md) · [Validation](docs/VALIDATION.md)

## Install

The installers are unsigned, so your OS may show a security warning the first
time. Full steps, no-admin installs, and uninstall instructions are in
[macOS](docs/INSTALL_MACOS.md), [Windows](docs/INSTALL_WINDOWS.md) and
[Linux](docs/INSTALL_LINUX.md).

**macOS.** Download `FadedBalancerPro-<version>-macos.zip` from the
[releases page](https://github.com/fabiocolor/Faded-Balancer-OFX/releases),
unzip it, and open the `.pkg`. If macOS blocks it:

- macOS 15+: System Settings → Privacy & Security → **Open Anyway**.
- macOS 14 and earlier: right-click the `.pkg` → **Open** → **Open**.

Or clear quarantine in Terminal:

```sh
xattr -dr com.apple.quarantine ~/Downloads/FadedBalancerPro-<version>-mac.pkg
```

**Windows.** Download `FadedBalancerPro-<version>-win64.zip`, extract it, and
run the `.exe`. If SmartScreen appears, click **More info** → **Run anyway**.
Without administrator rights, use the manual bundle ZIP with `OFX_PLUGIN_PATH`
(see [docs/INSTALL_WINDOWS.md](docs/INSTALL_WINDOWS.md)).

**Linux.**

```sh
tar -xzf FadedBalancerPro-<version>-linux-x86_64.tar.gz
cd FadedBalancerPro-<version>-linux-x86_64
./install.sh
```

For a user-only install without `sudo`, set
`OFX_INSTALL_DIR="$HOME/.local/share/OFX/Plugins"` and launch your host with
`OFX_PLUGIN_PATH="$OFX_INSTALL_DIR"`.

Restart your host after installing. Standard OFX plugin folders:
`/Library/OFX/Plugins` (macOS), `C:\Program Files\Common Files\OFX\Plugins`
(Windows), `/usr/OFX/Plugins` (Linux).

## Quick start

1. Add **Faded Balancer Pro** (under **Fabio Color**) to your clip:
   - **DaVinci Resolve:** drag it onto a node on the Color page, or add it in
     Fusion or Edit.
   - **Nuke / Natron:** Tab → "Faded Balancer Pro".
2. Park on a representative frame and press **Auto Balance**.
3. Check the result with **Before / After** and dial **Balance Strength** if
   needed.
4. If a known grey still carries a cast, place **Neutral Position** over it and
   press **Pick Neutral**.
5. Optionally refine one material under **Match One Colour**, match a colour
   still under **Match a Reference Still**, or export a `.cube` under **Export
   LUT**. Turn off **Before / After** and **Show Affected Colours** before
   rendering.

![Faded Balancer Pro 1.9 in DaVinci Resolve Studio](assets/documentation/resolve-1.9-panel.png)

| Control group | Controls |
| --- | --- |
| Balance | Auto Balance, Analysis Status, Balance Strength, Before / After, Neutral Position, Pick Neutral, Reset Balance |
| Match One Colour | Target Preset, Find Colour Again, Action, Match Strength, Show Affected Colours |
| Match a Reference Still | Reference Still, Choose Still…, Still encoding, Match Whole Frame, Use Reference Match, Whole-Frame Strength, Reference Status |
| Reel Settings | Balance Mode (Auto / Current Shot / Whole Reel / Current Frame), Reel, Clear reel memory |
| Export LUT | New .cube file, Choose .cube…, Export LUT |

Guides: [Quick Start](docs/QUICK_START_TUTORIAL.md) ·
[Workflows](docs/WORKFLOWS.md) ·
[Parameter Reference](docs/PARAMETER_REFERENCE.md) ·
[Film Fading Background](docs/BACKGROUND_FILM_FADING.md) ·
[FAQ](docs/FAQ.md) ·
[Troubleshooting](docs/TROUBLESHOOTING.md)

## Good to know

- Auto Balance targets chromogenic dye fading. Already-balanced prints and
  monochrome footage are left untouched; intentionally tinted shots can be
  dialled back with **Balance Strength** or bypassed.
- When a dye layer has faded completely into scanner noise, recovering it will
  bring up grain—lower **Balance Strength** or follow with chroma denoising.
- Tested in DaVinci Resolve Studio 21 on macOS (Metal), Windows (CUDA and AMD
  OpenCL) and Linux (CUDA), plus Phoenix Finish, DIAMANT-Film DustBuster+ 15
  and Natron 2.5. See [docs/VALIDATION.md](docs/VALIDATION.md). Premiere Pro
  and After Effects do not support OFX plugins.
- Release builds keep logging off by default. To capture a diagnostic log, set
  `OFX_PLUGIN_LOGFILE` before launching your host (see
  [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)).

## Build from source

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DENABLE_LOGGING_BY_DEFAULT=OFF -DBUILD_TESTING=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Platform build scripts (`build_unified_macos.sh`, `build_unified.ps1`) and
packaging steps are in [packaging/README.md](packaging/README.md).

## Support

Faded Balancer Pro is free and open source. If it saves you time, you can
support development on [Ko-fi](https://ko-fi.com/fabiocolor). Bug reports, test
footage and results from other OFX hosts are always welcome.

- [GitHub Issues](https://github.com/fabiocolor/Faded-Balancer-OFX/issues)
- [GitHub Discussions](https://github.com/fabiocolor/Faded-Balancer-OFX/discussions)

## Licence

- **Source code:** MIT ([LICENSE](LICENSE))
- **OpenFX headers** in `include/` and `lib/`: BSD 3-Clause
- **stb_image** in `deps/stb/`: Public Domain / MIT
