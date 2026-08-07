# macOS release artifacts and trust

This page explains how macOS release files are produced and what users can
verify before installation.

Workflow:
- `.github/workflows/release-macos.yml`

## What this does

- Builds `FadedBalancerPro.ofx.bundle` for macOS (`arm64` + `x86_64`)
- Publishes ZIP-first release assets by default
- Generates `SHA256SUMS.txt`
- Generates `MACOS_TRUST_NOTES.md` to help users handle Gatekeeper safely
- Optional `.pkg` output (unsigned) when enabled

## Release publication

- Push tag like `v1.7.0` to publish GitHub Release assets
- Or run manually in Actions (`macOS Release`)

Optional pkg controls:
- Manual run input: `include_pkg=true`
- Tag push variable: `RELEASE_INCLUDE_MAC_PKG=true`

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
