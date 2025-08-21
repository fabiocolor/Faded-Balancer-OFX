# MAINTAINER ONLY: This API reference is for developers.

## OFX Plugin API — Public Parameters

This document outlines the public parameters for the Faded Balancer PRO plugin, as exposed through the OFX API.

### Parameter Groups
Parameters are organized into the following groups, matching the plugin's UI:
- Global
- Per-Channel
- Mixing
- Replace
- Removal
- Output

### Core Parameters
- **Fade Correction:** `double` slider.
- **Preserve Luminance:** `boolean` checkbox.
- **Global/Per-Channel Controls:** `double3` parameters for Offset, Shadows, Midtones, Highlights.
- **Channel Mixer:** `double3x3` matrix parameter.
- **Mixing Mode:** `choice` parameter (enum) for Darken/Lighten operations.
- **Channel Removal Mode:** `choice` parameter (enum).
- **Output to Cineon:** `boolean` checkbox.

## Notes
- The C++ implementation should define these parameters using the OFX Image Effect API.
- The parameter names and ranges must follow `docs/development/PLUGIN_SPEC.md` and the DCTL reference.
- For detailed information on the OFX API, consult the official OpenFX documentation in `docs/vendor/vendor/openfx/`.
