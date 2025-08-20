DaVinci Resolve OFX Host Docs

Resolve-specific behavior and APIs are documented in Blackmagic Design's
Developer SDK. These materials are separate from the OpenFX spec and
require acceptance of BMD's license to download.

How to obtain:
- Visit: https://www.blackmagicdesign.com/developer/product/resolve
- Download the DaVinci Resolve Developer SDK (contains the OFX guide and examples).
- After download, place the SDK archive or extracted docs here under:
  - `internal/hosts/resolve/SDK/` (create this folder)

Suggested contents once installed:
- `SDK/Documentation/`: Resolve OFX and scripting PDFs
- `SDK/Samples/`: Resolve sample OFX and scripting projects
- `SDK/Include/`: Any Resolve-specific headers (if provided)

Notes:
- Resolve hosts OFX Image Effects. Most plugin behavior follows the
  OpenFX spec; host-specific quirks and parameter support are covered in
  the SDK docs.

