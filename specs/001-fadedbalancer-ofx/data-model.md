# Data Model: FadedBalancer OFX Plugin

This document defines the data model for the plugin's parameters, mirroring the DCTL reference.

## Parameter Groups

### 1. Channel Balance
-   **Description**: Per-channel color correction controls.
-   **Parameters**:
    -   `r_lift`, `g_lift`, `b_lift`: Float, Range [-1.0, 1.0], Default: 0.0
    -   `r_gamma`, `g_gamma`, `b_gamma`: Float, Range [-1.0, 1.0], Default: 0.0
    -   `r_gain`, `g_gain`, `b_gain`: Float, Range [-1.0, 1.0], Default: 0.0
    -   `r_offset`, `g_offset`, `b_offset`: Float, Range [-1.0, 1.0], Default: 0.0
-   **Toggle**: `balance_enabled`: Boolean, Default: true

### 2. Channel Copy
-   **Description**: Copy one color channel to another.
-   **Parameters**:
    -   `copy_r_to_g`: Boolean, Default: false
    -   `copy_r_to_b`: Boolean, Default: false
    -   `copy_g_to_r`: Boolean, Default: false
    -   `copy_g_to_b`: Boolean, Default: false
    -   `copy_b_to_r`: Boolean, Default: false
    -   `copy_b_to_g`: Boolean, Default: false
-   **Toggle**: `copy_enabled`: Boolean, Default: true

### 3. Channel Removal
-   **Description**: Zero out a color channel.
-   **Parameters**:
    -   `remove_r`: Boolean, Default: false
    -   `remove_g`: Boolean, Default: false
    -   `remove_b`: Boolean, Default: false
-   **Toggle**: `removal_enabled`: Boolean, Default: true

### 4. Global Controls
-   **Parameters**:
    -   `reset_all`: Button
    -   `diagnostics_info`: String (Read-only)

## Preset Serialization

Presets will be saved in JSON format. The format will store the 32-bit float value for each parameter.

**Example Preset:**
```json
{
  "version": "1.0",
  "parameters": {
    "r_lift": 0.1,
    "g_gamma": -0.25,
    "b_gain": 0.5
  }
}
```