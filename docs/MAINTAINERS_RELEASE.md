# Maintainer Release Notes

This page is for repository maintainers only.

End-user install instructions:
- `docs/INSTALL_WINDOWS.md`
- `docs/INSTALL_MACOS.md`
- `docs/INSTALL_HELP.md`

Maintainer release references:
- `docs/WINDOWS_RELEASE_SIGNING.md`
- `docs/MACOS_RELEASE_TRUST.md`
- `packaging/README.md`

Policy:
- Public GitHub release assets should remain end-user friendly.
- Technical security and submission material should remain with the maintainer, not in public release downloads.
- No GitHub Actions or any CI workflows. Never add `.github/workflows`. Releases for every platform are built locally by Fabio.

Winget/automation note (Windows installer):
- Use explicit Inno silent switches in manifests:
- `Silent: /VERYSILENT /SUPPRESSMSGBOXES /NOCANCEL /NORESTART /SP-`
- `SilentWithProgress: /SILENT /SUPPRESSMSGBOXES /NOCANCEL /NORESTART /SP-`
