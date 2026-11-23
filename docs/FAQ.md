# Faded Balancer Pro - FAQ

<p align="center">
  <a href="../README.md">Home</a> •
  <a href="BACKGROUND_FILM_FADING.md">Background & Science</a> •
  <a href="PRESET_GUIDE.md">Presets Guide</a> •
  <a href="PARAMETER_REFERENCE.md">Parameter Reference</a>
</p>

---

## Frequently Asked Questions

### My Mac/Windows blocks the download or plugin. Is it safe?

> **Yes.** The plugin is safe. If your system blocks the download or extracted plugin bundle, follow **[Install help](INSTALL_HELP.md)**.

---

### Do the UI sliders move when I select a preset?

> ✅ **Yes! This is a Pro feature advantage.**
>
> Unlike the standard DCTL version (which has DCTL format limitations), **Faded Balancer Pro updates all UI sliders** when you select a preset. This gives you full transparency - you can see exactly what values each preset applies and easily adjust from there.
>
> **Pro Workflow Benefits:**
> - See all preset parameter values immediately in the UI
> - Understand what each preset is doing
> - Fine-tune from the preset's values
> - Learn by examining preset configurations
>
> **How it works:** Presets use `setValue()` instead of `setValueAtTime()`, so no keyframes are created on your timeline. You get full visibility without timeline clutter.

---

### What does the `Preserve Luminance` checkbox do?

> It automatically renormalizes the image's luminance *after* any per-channel adjustments have been made. This helps maintain a consistent overall exposure while you correct specific color casts. Note that global adjustments will still affect the final brightness.
>
> **When to use:**
> - Enable when correcting color casts without changing overall brightness
> - Disable when brightness adjustments are part of your correction
>
> **Technical note:** Calculates luminance before and after per-channel corrections, then applies a compensating adjustment to maintain original brightness.

---

### When should I use `Diagnostic Log Preview`?

> Use it temporarily to compress positive values into a convenient display range while inspecting channel relationships. It is a monotonic preview curve, not Cineon encoding, a color-space conversion, or a delivery transform. Disable it before final output.

---

### When should I use two-point recovery instead of channel replacement?

> Use recovery when the faded record still contains useful texture but its black point or range no longer matches the healthier channels. Recovery preserves that surviving structure. Use replacement only when a channel is genuinely unusable, because replacement discards the target record and copies another one.
>
> In the OFX, choose **Recovery Target: Auto** or click **Analyze Current Frame** to have the plug-in inspect the current source pixels. It resolves to a visible target and fills editable endpoints only when one channel is uniquely imbalanced. See the [Channel Recovery guide](CHANNEL_RECOVERY.md) for details.

---

### My image looks worse after applying a preset. What should I do?

> Presets are intended as starting points, not one-click solutions. If a preset doesn't produce the desired result, try a different preset or start with manual adjustments.
>
> **Recommended workflow:**
> 1. Try 2-3 different presets to find the closest match
> 2. Use **Channel Preview** to diagnose which channel is most damaged
> 3. Adjust the **Fade Correction** slider (0.0-1.0) to control overall intensity
> 4. Fine-tune using per-channel **Midtones** controls
> 5. Save your refined settings as a custom preset for similar footage
>
> **Pro tip:** Since UI sliders update with presets in Faded Balancer Pro, you can examine exactly what each preset does and learn which parameters are most effective for your specific fading pattern.

---

### What is the difference between Channel Mixing and Channel Replacement?

> **Mixing** combines channels using `min` (Darken) or `max` (Lighten) composite operations. For example, `Red Darken With Green` will use `Red = min(Red, Green)` - darkening the red channel wherever it is brighter than the green channel. This is useful for subtle corrections.
>
> **Replacement** completely overwrites the pixel values of one channel with another (e.g., `Replace Red With Green` makes the red channel's data identical to the green channel's). This is a more aggressive tool, best used for correcting severe color casts where one channel is almost entirely gone.
>
> **When to use:**
> - **Mixing (Darken/Lighten):** Most common fading scenarios, preserves original channel information where useful
> - **Replacement:** Extreme cases where a channel is completely unusable (heavy noise, severe clipping, total color loss)

---

### How do the shadow/highlight mixing controls work? (v1.6.0)

> The **🎭 Mixing Shadows** and **🎭 Mixing Highlights** sliders control where mixing operations take effect in the image. Set to `1.0` for full effect in that tonal range, `0.0` for no effect.
>
> **Important:** These controls now affect both matrix mixing (e.g. Red from Green, Green from Red) and darken/lighten mixing (e.g. Red darken with Green). All channel mixing operations are masked to the selected tonal regions.
>
> **Example:** If blue is damaged only in shadows, set "Blue Darken With Green", then "Mixing Shadows = 1.0" and "Mixing Highlights = 0.0". This repairs blue shadows using green data while leaving highlights untouched. The same applies if you use matrix mixing (e.g. "Blue from Green")—the effect will only apply in the selected tonal region.
>
> **Film restoration use case:** This is perfect for film restoration where damage often occurs in specific tonal ranges (e.g., shadows crushed but highlights preserved, or vice versa).

---

### What does Donor Luminance do? (v1.6.0)

> The **🎭 Donor Luminance** slider (0.1-3.0, default 1.0) adjusts the brightness of the source channel before it's used in any mixing operation. Values < 1.0 darken the donor, values > 1.0 brighten it.
>
> **Important:** Donor Luminance now affects both matrix mixing and darken/lighten mixing. This gives you precise control over how aggressively the donor channel repairs the target channel for all types of mixing.
>
> **Example:** When using green to lighten blue, if green is too bright and over-corrects, lower Donor Luminance to 0.7-0.9 to reduce green's contribution. Conversely, if green is too dark, increase to 1.1-1.5. This works for both matrix and min/max mixing.
>
> **Pro tip:** Use Donor Luminance to fine-tune the strength of repairs, especially when the donor channel is not a perfect match for the target channel's original tonal range.

---

### What does Channel Preview do? (v1.6.0)

> **👁️ Channel Preview** lets you isolate individual channels (Red Only, Green Only, Blue Only) to inspect damage without using keyboard shortcuts. Essential for film restoration workflow to see exactly which channels need repair. Set back to "Normal" for standard color view.
>
> **Diagnostic workflow:**
> 1. Set Channel Preview to **Red Only** - Look for flat/washed out areas (typical in faded film)
> 2. Set to **Green Only** - Usually moderate contrast, healthiest channel
> 3. Set to **Blue Only** - Often excessive shadow detail, strongest channel
> 4. Compare all three to identify the problem channel(s)
> 5. Return to **Normal** and apply targeted corrections
>
> **What to look for:**
> - **Healthy channel:** Good contrast, detail in shadows and highlights
> - **Faded channel:** Flat, low contrast, washed out highlights, missing detail

---

### How do I save and share custom presets? (Pro Feature)

> ✅ **Custom preset support is a Faded Balancer Pro exclusive feature.**
>
> **To save a custom preset:**
> 1. Dial in your perfect correction settings
> 2. Enter a descriptive name in the **Preset Name** field (e.g., "Kodachrome 1970s Red Fade")
> 3. Click the **Save Preset** button
> 4. Your preset is saved as a JSON file
>
> **Preset locations:**
> - **macOS:** `~/Documents/FadedBalancerPro/Templates/`
> - **Windows:** `%USERPROFILE%\Documents\FadedBalancerPro\Templates\`
> - **Linux:** `~/Documents/FadedBalancerPro/Templates/`
>
> **To share presets:**
> Simply copy the `.json` file to a colleague's Templates folder. Presets are portable across platforms.
>
> **Reload to see new presets:** After adding preset files, reload the plugin to see them in the **Preset** dropdown.

---

### How does the unified build choose a GPU backend?

> The OFX host chooses the render backend from those compiled into the unified plug-in. The OFX support layer dispatches the host-owned buffer and queue/stream to **CUDA**, **Metal**, or **OpenCL** when the corresponding render flag is enabled; otherwise it uses **CPU**. The plug-in does not benchmark devices or independently select the “fastest” GPU.
>
> **How to verify the active backend:**
> Check the plugin log file (`FadedBalancerPro_Unified.log`) and look for:
> - `processImagesCUDA: Starting CUDA processing`
> - `processImagesMetal: Starting Metal processing`
> - `processImagesOpenCL: Starting OpenCL render`
> - `multiThreadProcessImages: CPU fallback active`
>
> Deprecated standalone builds are no longer supported. See the [validation matrix](VALIDATION.md) for combinations exercised in an installed host.

---

### Can I use Faded Balancer Pro in applications other than DaVinci Resolve?

> The plug-in is designed for multiple OFX hosts; verify the current release matrix below.
>
> Faded Balancer Pro targets OFX image-effect hosts including DaVinci Resolve, Phoenix, Vegas Pro, Natron, and Nuke. v1.7.0 has been exercised end-to-end in DaVinci Resolve Studio 20.3.3 on Apple Silicon Metal. The 1.9 working tree has been tested in DaVinci Resolve Studio 21 on Windows (CUDA) and in Natron 2.5 (CPU); see [Validation](VALIDATION.md) for what was run on each. Other hosts remain compatibility targets until they are repeated in the current release test matrix.
>
> **If the plugin fails to load in a specific host:**
> 1. **Check the log file first** (`FadedBalancerPro_Unified.log`) - It will show exactly where loading fails
> 2. Look for errors in the log file, especially during:
>    - Plugin discovery (`getPluginIDs()`)
>    - Plugin loading (`Factory::load()`)
>    - Plugin description (`Factory::describe()`)
>    - Context description (`Factory::describeInContext()`)
>    - Instance creation (`Factory::createInstance()`)
> 3. The log file includes host information (name, version, OFX API version) which helps diagnose compatibility issues
>
> See the [Troubleshooting Guide](TROUBLESHOOTING.md) for detailed instructions on using logs for debugging.
>
> The standard DCTL version only works in DaVinci Resolve.

---

### How is Faded Balancer Pro different from the standard DCTL version?

> **Faded Balancer Pro (OFX)** is the professional edition with enhanced features:
>
> | Feature | **Pro (OFX)** | Standard (DCTL) |
> |---------|---------------|-----------------|
> | **Current-frame analysis** | ✅ Detects a uniquely imbalanced channel from source pixels and derives recovery endpoints | ❌ Cannot inspect the frame outside per-pixel DCTL execution |
> | **UI Slider Updates** | ✅ Sliders show preset values | ❌ Sliders don't move (DCTL limitation) |
> | **Custom Presets** | ✅ Save/load as JSON | ❌ Built-in presets only |
> | **Multi-Platform** | OFX host targets; current validation is Resolve/Metal | Resolve only |
> | **GPU Acceleration** | Unified build with host-selected CUDA/Metal/OpenCL/CPU | Resolve's GPU pipeline |
> | **Manual processing** | DCTL v1.7 parity plus OFX analysis/reference extensions | Reference v1.7 implementation |
> | **Built-in Presets** | Same 10 presets | Same 10 presets |
>
> **Choose Pro if:** You want automatic image-aware channel diagnosis, custom presets, multi-platform support, or full UI transparency.
>
> **Choose Standard if:** You only use Resolve and want the simplest installation.

---

## Practical Usage Guidance

### Best Practices

- **Start with diagnosis:** Use Channel Preview to identify which channel(s) are damaged
- **Try presets first:** Test 2-3 presets before manual adjustments
- **Use Fade Correction:** Control overall intensity with the master slider (0.0-1.0)
- **Target specific tones:** Use Mixing Shadows/Highlights to restrict repairs to problem areas
- **Fine-tune donor strength:** Adjust Donor Luminance when mixing over/under-corrects
- **Save your work:** Create custom presets for footage with similar fading patterns
- **Build a library:** Over time, develop a preset library for different film stocks and fading types

### Workflow Summary

1. **Diagnose** → Channel Preview to identify damage
2. **Apply** → Select appropriate preset from dropdown
3. **Adjust** → Fade Correction slider for intensity
4. **Refine** → Per-channel LGGO and mixing controls
5. **Save** → Custom preset for reuse

---

<p align="center">
  <a href="../README.md">Back to Home</a> •
  <a href="QUICK_START_TUTORIAL.md">Quick Start Tutorial</a> •
  <a href="PRESET_GUIDE.md">Preset Guide</a>
</p>
