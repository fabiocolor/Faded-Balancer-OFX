# Research Plan: FadedBalancer OFX Plugin

All open questions from the initial specification have been resolved.

## Final Decisions

-   **DCTL Parity Baseline**: The official reference is the `v1.4.0` release of the `Faded-Balancer-DCTL` repository.
-   **Slider Precision**: All calculations and parameters will use 32-bit float precision.
-   **Extended Range Limits**: This feature has been removed from the scope. There will be no extended parameter ranges.
-   **Linearization Policy**: The plugin will assume the host provides linearized image data.
-   **Target Platforms**:
    -   **macOS**: Monterey or newer (as supported by DaVinci Resolve).
    -   **Windows**: Windows 11.
    -   **Linux**: CentOS/Rocky Linux (as supported by DaVinci Resolve).