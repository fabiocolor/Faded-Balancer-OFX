<p align="center">
  <a href="../README.md">Home</a> •
  <a href="BACKGROUND_FILM_FADING.md">Background & Science</a> •
  <a href="presets_companion.md">Presets Companion</a> •
  <a href="FAQ.md">FAQ</a>
</p>

# Faded Balancer PRO — FAQ (plain)

Short answers for colorists and restoration technicians. For technical notes contact info@fabiocolor.com.

<details>
<summary>What is this?</summary>
- A small DCTL that helps fix faded film scans by rebalancing red, green, and blue and recovering midtone contrast.
</details>

<details>
<summary>When to use it?</summary>
- Use it early on scanned film that looks magenta/purple, washed out, or low in contrast.
</details>

<details>
<summary>Main controls (plain):</summary>
- Fade Correction: gentle contrast + color boost for faded footage.
- Preserve Luminance: keeps overall brightness similar after color tweaks.
- Global / Per-Channel: Offset, Shadows, Midtones, Highlights.
- Mixing / Replace / Remove: borrow or mute channels to fix bad dye layers.
</details>

<details>
<summary>Quick workflow:</summary>
1. Pick a preset that looks close.
2. Set Fade Correction for midtone contrast.
3. Adjust Global then Per-Channel sliders.
4. Use Preserve Luminance if brightness changed.
</details>

<details>
<summary>Safety tips:</summary>
- Work on copies; keep originals safe.
- Avoid extreme shadow boosts (noise).
- Small midtone changes first.
</details>

<details>
<summary>Install:</summary>
- Build the C++ source code to generate the `FadedBalancerPro.ofx.bundle`.
- Copy the `.ofx.bundle` to the OFX plugins directory on your system and restart your OFX host (e.g., DaVinci Resolve, Natron).
  - **macOS:** `/Library/OFX/Plugins/`
  - **Windows:** `C:\Program Files\Common Files\OFX\Plugins\`
  - **Linux:** `/usr/OFX/Plugins/`
</details>

For detailed examples and technical notes contact info@fabiocolor.com.
