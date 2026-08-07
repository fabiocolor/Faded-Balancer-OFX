# Windows release artifacts and trust

This page explains how Windows release files are produced, signed when
configured, and verified after download.

This repo now includes a GitHub Actions workflow at:
- `.github/workflows/release-windows.yml`

It builds the Windows OFX bundle, generates `SHA256SUMS.txt`, and emits a GitHub artifact attestation.
By default, releases are ZIP-first (no installer EXE).

## Triggering releases

- Push a tag like `v1.7.0` to build and publish a GitHub Release.
- Or run the workflow manually from **Actions -> Windows Release**.
- For manual runs, set `include_installer=true` if you want an installer EXE.
- For tag pushes, set repo variable `RELEASE_INCLUDE_INSTALLER=true` to include installer EXEs.

## Packaging mode (default is safer)

- Default: ZIP-only (`FadedBalancerPro-ofx-bundle-win64.zip`)
- Optional: add Inno Setup installer EXE

ZIP-only reduces antivirus/SmartScreen friction compared with custom installer-first distribution.

## Signing modes

The workflow auto-selects one mode:

1. `signpath` (preferred when configured)
2. `pfx`
3. `none`

### Mode 1: SignPath (free for eligible open-source projects)

Configure:

- Secret: `SIGNPATH_API_TOKEN`
- Variable: `SIGNPATH_ORGANIZATION_ID`
- Variable: `SIGNPATH_PROJECT_SLUG`
- Variable: `SIGNPATH_SIGNING_POLICY_SLUG`

Notes:
- Requires SignPath GitHub integration and policy setup.
- The workflow uploads unsigned artifacts, waits for signing, then replaces payload with signed files.

### Mode 2: Local cert with SignTool (PFX)

Configure:

- Secret: `WIN_CERT_PFX_BASE64` (base64-encoded `.pfx`)
- Secret: `WIN_CERT_PASSWORD`
- Optional variable: `WIN_TIMESTAMP_URL`

If `WIN_TIMESTAMP_URL` is not set, default is:
- `http://timestamp.digicert.com`

Create base64 string (PowerShell):

```powershell
[Convert]::ToBase64String([IO.File]::ReadAllBytes("C:\path\to\codesign.pfx"))
```

## Outputs

Workflow always publishes:

- `FadedBalancerPro-ofx-bundle-win64.zip`
- `SHA256SUMS.txt`
- `DEFENDER_SUBMISSION.md` (copy/paste template for Microsoft portal)
- `DEFENDER_SUBMISSION.json` (machine-readable metadata + hashes)

Workflow publishes installer EXE only when installer mode is enabled:

- `FadedBalancerPro-<version>-win64.exe`

And also:

- Workflow artifact upload (`fadedbalancer-windows-release`)
- GitHub provenance attestation for `dist/*`

## Local verification after download

Check Authenticode signature (if using signed EXE inside installer ZIP):

```powershell
Get-AuthenticodeSignature .\FadedBalancerPro-1.7.0-win64.exe | Format-List *
```

Check hash:

```powershell
Get-FileHash .\FadedBalancerPro-ofx-bundle-win64.zip -Algorithm SHA256
```

## Defender false positives

If Microsoft Defender flags a signed release, submit the exact binary in Microsoft Security Intelligence file submission portal and include the SHA256.
To speed this up, open `DEFENDER_SUBMISSION.md` from the workflow artifacts/release assets and use that text directly in the portal.
