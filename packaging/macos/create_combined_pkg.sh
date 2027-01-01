#!/bin/bash
################################################################################
# Create a single macOS .pkg that can Install or Uninstall Faded Balancer Pro.
# User double-clicks one file and chooses "Install" or "Uninstall" in the installer.
#
# Requires: plugin built first (./build_unified_macos.sh --clean)
# Usage: ./packaging/macos/create_combined_pkg.sh [version]
################################################################################

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
BUILD_DIR="$REPO_ROOT/build_unified"
BUNDLE_NAME="FadedBalancerPro.ofx.bundle"
VERSION="${1:-1.10.0}"
OUTPUT_DIR="$SCRIPT_DIR/output"
STAGING_DIR="$SCRIPT_DIR/staging"
STAGING_UNINSTALL="$SCRIPT_DIR/staging_uninstall"
SCRIPTS_UNINSTALL="$SCRIPT_DIR/scripts_uninstall"
FINAL_PKG="FadedBalancerPro-${VERSION}-mac.pkg"

# Check bundle exists
if [[ ! -d "$BUILD_DIR/$BUNDLE_NAME" ]]; then
    echo "Error: Plugin bundle not found at $BUILD_DIR/$BUNDLE_NAME"
    echo "Run ./build_unified_macos.sh --clean first (from repo root)."
    exit 1
fi

mkdir -p "$OUTPUT_DIR"
rm -f "$OUTPUT_DIR/_install.pkg" "$OUTPUT_DIR/_uninstall.pkg" "$OUTPUT_DIR/$FINAL_PKG"

echo "Faded Balancer Pro - Combined Install/Uninstall Package"
echo "======================================================="
echo "Version: $VERSION"
echo ""

# ---- Install component ----
echo "Building install component..."
rm -rf "$STAGING_DIR"
mkdir -p "$STAGING_DIR/Library/OFX/Plugins"
cp -R "$BUILD_DIR/$BUNDLE_NAME" "$STAGING_DIR/Library/OFX/Plugins/"
rm -f "$STAGING_DIR/Library/OFX/Plugins/$BUNDLE_NAME/Contents/Info.plist" 2>/dev/null || true
rm -f "$STAGING_DIR/Library/OFX/Plugins/$BUNDLE_NAME/Contents/PkgInfo" 2>/dev/null || true

pkgbuild --root "$STAGING_DIR" \
  --identifier "com.fabiocolor.FadedBalancerPro" \
  --version "$VERSION" \
  --install-location "/" \
  "$OUTPUT_DIR/_install.pkg"
rm -rf "$STAGING_DIR"

# ---- Uninstall component ----
echo "Building uninstall component..."
rm -rf "$STAGING_UNINSTALL"
mkdir -p "$STAGING_UNINSTALL/Library/OFX/Plugins"
touch "$STAGING_UNINSTALL/Library/OFX/Plugins/.FadedBalancerProUninstall"
chmod +x "$SCRIPTS_UNINSTALL/postinstall"

pkgbuild --root "$STAGING_UNINSTALL" \
  --identifier "com.fabiocolor.FadedBalancerPro.uninstall" \
  --version "$VERSION" \
  --install-location "/" \
  --scripts "$SCRIPTS_UNINSTALL" \
  "$OUTPUT_DIR/_uninstall.pkg"
rm -rf "$STAGING_UNINSTALL"

# ---- Distribution and product ----
echo "Building combined package..."
sed "s/@VERSION@/$VERSION/g" "$SCRIPT_DIR/distribution.dist.xml.in" > "$OUTPUT_DIR/distribution.dist.xml"

productbuild \
  --distribution "$OUTPUT_DIR/distribution.dist.xml" \
  --package-path "$OUTPUT_DIR" \
  "$OUTPUT_DIR/$FINAL_PKG"

# Remove intermediates (optional: keep for debugging)
rm -f "$OUTPUT_DIR/_install.pkg" "$OUTPUT_DIR/_uninstall.pkg" "$OUTPUT_DIR/distribution.dist.xml"

echo ""
echo "Done. Single package (Install or Uninstall):"
echo "  $OUTPUT_DIR/$FINAL_PKG"
echo ""
echo "Users: Double-click the .pkg, choose Install or Uninstall, enter password, then restart Resolve if needed."
echo ""
