# Windows release artifacts and trust

Releases are built locally on Windows x64 with `.\build_unified.ps1 -NoInstall`
(MSVC + static CUDA runtime + delay-loaded OpenCL) and packaged with Inno Setup
(`packaging\windows\FadedBalancerPro.iss`).

## Release files

- `FadedBalancerPro-<version>-win64.zip` — Inno Setup `.exe` installer
- `FadedBalancerPro-ofx-bundle-win64.zip` — standalone `FadedBalancerPro.ofx.bundle`
- `SHA256SUMS` — SHA-256 checksums for every file in the release

## Verifying a download

Compare the SHA-256 checksum against `SHA256SUMS` from the release page:

```powershell
Get-FileHash .\FadedBalancerPro-<version>-win64.zip -Algorithm SHA256
```

## SmartScreen and signing

Installers are currently unsigned, so Windows SmartScreen may show a warning on
first run. Click **More info** → **Run anyway**, or use the manual bundle ZIP
(see [Install on Windows](INSTALL_WINDOWS.md)).

If a code-signing certificate (PFX) is added later, sign locally with
`SignTool` and a timestamp server (such as `http://timestamp.digicert.com`).
Never commit certificates or passwords to the repository.
