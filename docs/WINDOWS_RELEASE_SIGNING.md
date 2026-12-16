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

## Antivirus false positives

Unsigned Inno Setup installers occasionally trip generic heuristic engines on
VirusTotal. 1.9.1 drew `BehavesLike.Win32.ObfuscatedPoly` (Skyhigh) and
`Malicious` (APEX) on the installer, 2 of 69 engines, with a clean sandbox
verdict and no network activity ([issue #2](https://github.com/fabiocolor/Faded-Balancer-OFX/issues/2)).
After each release:

1. Check the installer and `FadedBalancerPro.ofx` hashes on VirusTotal.
2. Report any detections to the vendors as false positives. The contacts are
   listed on VirusTotal's
   [False Positive Contacts](https://docs.virustotal.com/docs/false-positive-contacts)
   page. Include the hash, the VirusTotal link, the detection name and the
   release URL.
3. Submit the installer to Microsoft as clean software at
   <https://www.microsoft.com/en-us/wdsi/filesubmission> (choose
   *Software developer* → *Incorrectly detected as malware/malicious*).

Every rebuild changes the hashes, so repeat these steps for each release.

## Future signing options

Paid signing is on hold until the project receives donations. Options checked
in December 2026:

- **SignPath Foundation** (free for OSS): requires builds on a trusted CI
  service and bans proprietary components; the statically linked CUDA runtime
  needs their sign-off first. The publisher shown is SignPath Foundation.
- **Certum Open Source Code Signing in the cloud** (about €49/year): works with
  local `signtool` builds, issued to an individual as "Open Source Developer".
- **Azure Artifact Signing** (about $9.99/month): works with local `signtool`;
  individual identity validation may be limited to the US and Canada.

If a code-signing certificate (PFX) is added later, sign locally with
`SignTool` and a timestamp server (such as `http://timestamp.digicert.com`).
Never commit certificates or passwords to the repository.
