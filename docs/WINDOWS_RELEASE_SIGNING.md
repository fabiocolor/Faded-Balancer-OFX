# Windows release artifacts and trust

This page explains how Windows release files are produced, signed when
configured, and verified after download.

Releases for every platform are built locally by Fabio. There are no GitHub
Actions or CI workflows.

## Building and packaging

Build the plug-in on Windows with `./build_unified.ps1`, then package as
described in `packaging/README.md`. By default, releases are ZIP-first (no
installer EXE). Build an Inno Setup installer only when you want an installer
EXE.

ZIP-only reduces antivirus/SmartScreen friction compared with custom
installer-first distribution.

## Signing

If a release is signed, do it locally with SignTool and a code-signing
certificate (PFX). If no timestamp URL is set, the usual default is
`http://timestamp.digicert.com`.

Do not commit the PFX, its password, or a base64 encoding of the cert.

Create a base64 string of a PFX only when you need to move the cert (PowerShell):

```powershell
[Convert]::ToBase64String([IO.File]::ReadAllBytes("C:\path\to\codesign.pfx"))
```

## Outputs

Typical public assets:

- `FadedBalancerPro-ofx-bundle-win64.zip`
- `SHA256SUMS.txt`
- `DEFENDER_SUBMISSION.md` (copy/paste template for the Microsoft portal)
- `DEFENDER_SUBMISSION.json` (machine-readable metadata and hashes)

Installer EXE only when installer packaging is enabled:

- `FadedBalancerPro-<version>-win64.exe`

## Local verification after download

Check Authenticode signature (if using a signed EXE inside the installer ZIP):

```powershell
Get-AuthenticodeSignature .\FadedBalancerPro-1.7.0-win64.exe | Format-List *
```

Check hash:

```powershell
Get-FileHash .\FadedBalancerPro-ofx-bundle-win64.zip -Algorithm SHA256
```

## Defender false positives

If Microsoft Defender flags a signed release, submit the exact binary in the
Microsoft Security Intelligence file submission portal and include the SHA256.
To speed this up, open `DEFENDER_SUBMISSION.md` from the release assets and use
that text directly in the portal.
