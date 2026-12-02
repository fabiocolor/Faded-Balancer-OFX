# Faded Balancer Pro

[![Version](https://img.shields.io/badge/version-1.9.1-blue?style=flat-square)](https://github.com/fabiocolor/Faded-Balancer-OFX/releases)
[![Licence](https://img.shields.io/badge/licence-MIT-green?style=flat-square)](LICENSE)
[![Platform](https://img.shields.io/badge/platform-macOS%20%7C%20Windows%20%7C%20Linux-lightgrey?style=flat-square)](#install)

Free, open-source OFX plugin that corrects chromogenic dye fading in scanned
film, for DaVinci Resolve, Nuke, Natron and other OFX hosts. Built for archives,
educators and small restoration projects.

![Faded Balancer Pro 1.9 in DaVinci Resolve](assets/documentation/demo-1.9.gif)

[Full-quality MP4 (1080p, 29 s)](assets/documentation/demo-1.9.mp4)

When colour film from the 1950s–1980s ages, its cyan (and sometimes yellow) dye
layer fades while the magenta or red layers survive, leaving the familiar pink
or crimson cast. Faded Balancer Pro models that optical-density loss directly
from the image, recovers neutral blacks, midtones and highlights without
crushing dark scenes or shifting healthy prints, and lets you refine the result
with neutral picks, single-colour targets, reference stills and 3D `.cube` LUT
export.

Runs on the GPU (Apple Metal, NVIDIA CUDA, and OpenCL for AMD, Intel and
NVIDIA) with a CPU fallback. Every backend uses the same math, so renders match
across machines.

## What's in it

One effect covers the full restoration pass:

- **Auto Balance:** park on a representative frame and press **Auto Balance**.
  The optical-density solver measures the active picture area (ignoring
  letterbox bars and clipped overscan edges), balances one- and two-channel dye
  fades, and leaves already-balanced prints alone.
- **Pick Neutral:** if a known grey still carries a cast, place **Neutral
  Position** over it and press **Pick Neutral** to anchor the solve.
- **Shared Reel Memory:** give shots from the same reel a shared **Reel** name
  so Auto Balance pools measurements across shots, keeps shot-to-shot balance
  consistent, and protects odd-one-out scenes (firelight, monochrome inserts).
- **Match One Colour:** pick a target preset (skin tones, foliage, skies) or a
  custom colour, inspect affected pixels with **Show Affected Colours**, and
  dial **Match Strength**.
- **Match a Reference Still:** load a PNG or JPEG colour reference (or wire the
  optional **Reference** input pin) and press **Match Whole Frame** to align hue
  and chroma to a surviving colour copy.
- **Export LUT:** write the active Auto Balance and Reference Match transform to
  a 33×33×33 `.cube` file for grading, dailies or archival documentation.
- **Before / After:** split-screen wipe directly in the viewer.

## What it does

Real archival film scans balanced in DaVinci Resolve Studio with one click of
**Auto Balance**.

**Before / After split wipes.** Night exterior with red siren, bright magenta
1976 print, and heavy red-faded letterboxed 4:3 print.

![Before and after split wipes across three faded film scans](assets/documentation/before-after-wipes.jpg)

**One-click Auto Balance (Windows CUDA).** Full-frame faded scans balanced live
with the RGB parade snapping into alignment.

![One-click Auto Balance in DaVinci Resolve on Windows CUDA](assets/documentation/auto-balance-cuda.gif)

[Full-quality MP4 (1080p, 13 s)](assets/documentation/auto-balance-cuda.mp4)

> **New in 1.9.** Optical-density Auto Balance with dark-shot highlight
> protection and healthy-print guard, shared Reel Memory across shots,
> whole-frame Reference Still matching, and direct 3D `.cube` LUT export.
> [Release notes](docs/RELEASE_v1.9.1.md) · [What was tested](docs/VALIDATION.md)

## Install

The installers are unsigned. I don't pay for an Apple Developer ID or a Windows
code-signing certificate, so the first time you'll get a warning. This is how to
get past it. Full details, zero-admin workshop installs and uninstalling are in
[macOS](docs/INSTALL_MACOS.md), [Windows](docs/INSTALL_WINDOWS.md) and
[Linux](docs/INSTALL_LINUX.md).

**macOS.** Download `FadedBalancerPro-<version>-macos.zip` from the
[releases page](https://github.com/fabiocolor/Faded-Balancer-OFX/releases),
unzip it and open the `.pkg`. macOS will block it the first time:

- macOS 15 and later: System Settings → Privacy & Security → **Open Anyway**.
- macOS 14 and earlier: right-click the `.pkg` → **Open** → **Open**.

Or remove the quarantine flag in Terminal and open it normally:

```sh
xattr -dr com.apple.quarantine ~/Downloads/FadedBalancerPro-<version>-mac.pkg
```

**Windows.** Download `FadedBalancerPro-<version>-win64.exe` (or the
`-win64.zip` and extract it) and run it. When SmartScreen says "Windows
protected your PC", click **More info** → **Run anyway**. It needs administrator
rights for the shared OFX folder; if you don't have admin rights, use the manual
bundle ZIP with `OFX_PLUGIN_PATH` (see [docs/INSTALL_WINDOWS.md](docs/INSTALL_WINDOWS.md)).

**Linux.**

```sh
tar -xzf FadedBalancerPro-<version>-linux-x86_64.tar.gz
cd FadedBalancerPro-<version>-linux-x86_64
./install.sh
```

`install.sh` uses `sudo` only when the destination folder needs it (for a
no-admin install, set `OFX_INSTALL_DIR="$HOME/.local/share/OFX/Plugins"` and
launch your host with `OFX_PLUGIN_PATH="$OFX_INSTALL_DIR"`).

Restart your host afterwards. The plugin goes in the standard OFX folder:
`/Library/OFX/Plugins` (macOS), `C:\Program Files\Common Files\OFX\Plugins`
(Windows) or `/usr/OFX/Plugins` (Linux).

## Quick start

1. Add **Faded Balancer Pro 1.9** to the faded shot:
   - **DaVinci Resolve:** drag it onto a node on the Color page, or add it on
     the Fusion or Edit page.
   - **Nuke / Natron:** Tab → "Faded Balancer Pro".
2. Park on a representative frame and press **Auto Balance**. **Analysis
   Status** reports whether it balanced from the shot, pooled the reel, or left
   an already-balanced print untouched.
3. Check the result with **Before / After** and adjust **Balance Strength** if
   needed.
4. If a known grey still has a tint, set **Neutral Position** over it and press
   **Pick Neutral**.
5. Optional: refine a single material under **Match One Colour**, align to a
   surviving colour still under **Match a Reference Still**, or export the
   transform under **Export LUT**. Turn off **Before / After** and **Show
   Affected Colours** before rendering.

The [quick start tutorial](docs/QUICK_START_TUTORIAL.md) walks through the full
workflow, including DustBuster+ continuous-reel ranges.

![Faded Balancer Pro 1.9 in DaVinci Resolve Studio](assets/documentation/resolve-1.9-panel.png)

DaVinci Resolve Studio 21 (Color page), showing a restored 35mm faded print,
aligned RGB parade scopes, and the Faded Balancer Pro 1.9 panel on the right.

| Control group | Controls |
| --- | --- |
| Balance | Auto Balance, Analysis Status, Balance Strength, Before / After, Neutral Position, Pick Neutral, Reset Balance |
| Match One Colour | Target Preset, Find Colour Again, Action, Match Strength, Show Affected Colours |
| Match a Reference Still | Reference Still, Choose Still…, Still encoding, Match Whole Frame, Use Reference Match, Whole-Frame Strength, Reference Status |
| Reel Settings | Balance Mode (Auto / Shot only / Whole reel), Reel, Clear reel memory |
| Export LUT | New .cube file, Choose .cube…, Export LUT |

Additional guides: [Quick Start](docs/QUICK_START_TUTORIAL.md) ·
[Parameter Reference](docs/PARAMETER_REFERENCE.md) ·
[Film Fading Background](docs/BACKGROUND_FILM_FADING.md) ·
[Workflows](docs/WORKFLOWS.md) ·
[FAQ](docs/FAQ.md) ·
[Troubleshooting](docs/TROUBLESHOOTING.md)

## Limits

- Auto Balance targets chromogenic dye fading (magenta, red, cyan/blue casts).
  Well-preserved prints, monochrome film, and intentionally tinted scenes are
  left alone on purpose; use **Pick Neutral** or **Match a Reference Still**
  when you want to force a match on unusual material.
- Severe fading where a dye layer has vanished completely into scanner noise
  cannot be recovered without bringing up grain in that channel; dial back
  **Balance Strength** or follow with colour-channel denoising.
- Tested live on DaVinci Resolve Studio 21 across macOS (Apple Silicon Metal),
  Windows (NVIDIA CUDA and AMD OpenCL) and Linux (CPU fallback), plus earlier
  1.9 qualifications in Phoenix Finish, DIAMANT-Film DustBuster+ 15 and Natron
  2.5. Full details are in [docs/VALIDATION.md](docs/VALIDATION.md). Premiere
  Pro and After Effects aren't supported since they don't load OFX plugins.

Release builds keep logging off by default. To capture a diagnostic log when
reporting an issue, launch your host with `OFX_PLUGIN_LOGFILE` set to a writable
file path (see [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)).

## Build from source

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DENABLE_LOGGING_BY_DEFAULT=OFF -DBUILD_TESTING=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Platform build scripts (`build_unified_macos.sh`, `build_unified.ps1`) and
packaging steps are in [packaging/README.md](packaging/README.md). There is no
CI service. Releases are built and checked locally.

## Support

Faded Balancer Pro is free and open source, and I make it in my own time. If it
saves you work, you can support it on [Ko-fi](https://ko-fi.com/fabiocolor).
Contributions, bug reports and test footage are welcome too.

- Issues: [GitHub Issues](https://github.com/fabiocolor/Faded-Balancer-OFX/issues)
- Discussions: [GitHub Discussions](https://github.com/fabiocolor/Faded-Balancer-OFX/discussions)

Results from hosts, systems and GPUs I haven't tested are very welcome.

## Licence

- **Source code:** MIT. See [LICENSE](LICENSE).
- **OpenFX headers** in `include/` and `lib/`: BSD 3-Clause.
- **stb_image** in `deps/stb/`: Public Domain / MIT.

<div align="center">
  <sub>Film restoration tools for archives, educators and preservation projects</sub>
</div>
