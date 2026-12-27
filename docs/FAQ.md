# FAQ

[Home](../README.md) | [Quick Start](QUICK_START_TUTORIAL.md) | [Workflows](WORKFLOWS.md) | [Parameter Reference](PARAMETER_REFERENCE.md)

---

### My Mac or Windows PC warns about the installer. Is it safe?

Yes. The installers are unsigned because the project is free and open source
without paid code-signing certificates. See [Install help](INSTALL_HELP.md) for
how to open them on macOS and Windows.

### An antivirus scanner or VirusTotal flags the Windows installer. Is it malware?

No. A small number of engines (for example 2 out of about 70 on VirusTotal for
1.9.1) flag the unsigned Inno Setup installer with generic heuristic verdicts.
The installer only copies the plugin into
`C:\Program Files\Common Files\OFX\Plugins\`, and the plugin makes no network
connections. Check your download against `SHA256SUMS` and, if your scanner
still objects, install the plugin bundle ZIP instead. See
[Antivirus warnings](INSTALL_WINDOWS.md#antivirus-warnings).

A winget package is awaiting Microsoft's approval, and we're looking for a free
way to code-sign future Windows releases.

### Why did Auto Balance leave my clip untouched?

Auto Balance looks for film dye fading and skips footage that is already
balanced, monochrome, or lacks enough neutral evidence on the parked frame. Try
another representative frame, or use **Pick Neutral** or **Match a Reference
Still** if you want to force a correction.

### What happens to white titles and coloured title cards?

White titles over live-action footage stay neutral automatically. Full-frame
coloured title cards (such as white text on a solid red card) look like a colour
cast to Auto Balance, so bypass the plugin on those cards or let them inherit
the balance from nearby live-action shots via **Reel** memory.

### What about intentionally tinted scenes?

Auto Balance cannot tell a deliberate night tint or sepia grade apart from dye
fading and will pull it toward neutral. Lower **Balance Strength**, bypass the
plugin on that shot, or balance first and recreate the tint in a separate
grading node.

### What does "held back" mean in Reference Status?

When a hue barely survives in the faded scan, stretching it to match a
reference still mostly amplifies grain. **Match Whole Frame** caps the chroma
boost on those weak hues and reports how many sectors were held back.

### How does Shared Reel Memory work?

Give shots from the same film reel the same **Reel** name under **Reel
Settings**. Auto Balance stores compact per-shot samples on your computer and
pools them across shots so cuts stay consistent, while protecting outlier shots
like firelight or monochrome inserts. Use **Clear reel memory** to reset a
reel; grades already applied to shots stay intact.

### Can I export a `.cube` LUT?

Yes. Click **Export LUT** to save the active Auto Balance and Reference Match
as a 33×33×33 `.cube` file.

### Which GPU backends are supported?

One unified plugin includes Apple Metal (macOS), NVIDIA CUDA (Windows and
Linux), OpenCL (AMD, Intel, NVIDIA), and a CPU fallback. Your OFX host chooses
the active backend automatically, and all backends produce matching output.

### Which host applications work?

DaVinci Resolve, free and Studio (macOS, Windows, Linux), Nuke, Natron, Phoenix Finish,
and DIAMANT-Film DustBuster+ 15. The Resolve tests so far are on Studio. See
[Validation](VALIDATION.md) for what has been tested live. Adobe Premiere Pro and After
Effects do not support OFX plugins.

### How does Faded Balancer Pro (OFX) compare to the DCTL edition?

| Feature | Faded Balancer Pro (OFX) | Standard (DCTL) |
| --- | --- | --- |
| Optical-density Auto Balance | Yes | No |
| Shared Reel Memory | Yes | No |
| Pick Neutral & Match One Colour | Yes | No |
| Match a Reference Still | Yes | No |
| 3D `.cube` LUT export | Yes | No |
| DaVinci Resolve | Free and Studio | Studio only (DCTLs do not run in Resolve Free) |
| Other OFX hosts | Nuke, Natron, Phoenix, DustBuster+ and other OFX hosts | None (Resolve only) |
| GPU acceleration | Metal, CUDA, OpenCL + CPU fallback | Resolve GPU pipeline |
| Manual preset grading | Preserved for older projects | Built-in 10 presets |
