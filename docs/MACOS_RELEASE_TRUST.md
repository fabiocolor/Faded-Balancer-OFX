# macOS release artifacts and trust

This page explains how macOS release files are produced and what users can
verify before installation.

Releases for every platform are built locally by Fabio. There are no GitHub
Actions or CI workflows.

## What this does

- Builds `FadedBalancerPro.ofx.bundle` for macOS (`arm64` + `x86_64`) with `./build_unified_macos.sh`
- Publishes ZIP-first release assets by default
- Generates `SHA256SUMS.txt`
- Generates `MACOS_TRUST_NOTES.md` to help users handle Gatekeeper safely
- Optional `.pkg` output (unsigned) with `./packaging/macos/create_combined_pkg.sh`

## Outputs

Always:

- `FadedBalancerPro-ofx-bundle-macos.zip`
- `SHA256SUMS.txt`
- `MACOS_TRUST_NOTES.md`

Optional:

- `FadedBalancerPro-<version>-mac.pkg`

## Important limitation

Without Apple Developer ID signing and notarization, some macOS users will still see Gatekeeper warnings.

## Signed-release path

When ready for paid Apple Developer account setup:

1. Sign artifacts with Developer ID
2. Notarize with `notarytool`
3. Staple notarization ticket
