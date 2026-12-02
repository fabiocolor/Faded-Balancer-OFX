# macOS release artifacts and trust

Releases are built locally as Universal binaries (`arm64` + `x86_64`) with
`./build_unified_macos.sh --clean --no-install` and packaged with
`./packaging/macos/create_combined_pkg.sh`.

## Release files

- `FadedBalancerPro-<version>-macos.zip` — combined Install/Uninstall `.pkg`
- `FadedBalancerPro-ofx-bundle-macos.zip` — standalone `FadedBalancerPro.ofx.bundle`
- `SHA256SUMS` — SHA-256 checksums for every file in the release

## Gatekeeper

Installers are currently unsigned and not notarized, so macOS shows a
Gatekeeper warning on first open. See [Install help](INSTALL_HELP.md) for how
to allow the installer or clear the quarantine attribute.

When Apple Developer ID signing is configured in the future, release packages
will be signed with Developer ID, notarized via `notarytool`, and stapled.
