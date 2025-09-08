#!/bin/bash
# Install FadedBalancer plugins into /Library/OFX/Plugins using a macOS auth dialog
set -euo pipefail

CPU_BUNDLE="$HOME/Library/OFX/Plugins/FadedBalancerPro.ofx.bundle"
GPU_TEST_BUNDLE="$HOME/Library/OFX/Plugins/FadedBalancerMetalTest.ofx.bundle"
GPU_FULL_BUNDLE="$HOME/Library/OFX/Plugins/FadedBalancerProMetal.ofx.bundle"

if ! command -v osascript >/dev/null 2>&1; then
  echo "osascript not available; falling back to sudo"
  sudo mkdir -p /Library/OFX/Plugins
  [ -d "$CPU_BUNDLE" ] && sudo rm -rf /Library/OFX/Plugins/FadedBalancerPro.ofx.bundle && sudo cp -R "$CPU_BUNDLE" /Library/OFX/Plugins/
  [ -d "$GPU_TEST_BUNDLE" ] && sudo rm -rf /Library/OFX/Plugins/FadedBalancerMetalTest.ofx.bundle && sudo cp -R "$GPU_TEST_BUNDLE" /Library/OFX/Plugins/
  [ -d "$GPU_FULL_BUNDLE" ] && sudo rm -rf /Library/OFX/Plugins/FadedBalancerProMetal.ofx.bundle && sudo cp -R "$GPU_FULL_BUNDLE" /Library/OFX/Plugins/
  sudo rm -f /Library/OFX/Plugins/FadedBalancerPro.ofx.bundle/Contents/Info.plist /Library/OFX/Plugins/FadedBalancerPro.ofx.bundle/Contents/PkgInfo 2>/dev/null || true
  sudo rm -f /Library/OFX/Plugins/FadedBalancerMetalTest.ofx.bundle/Contents/Info.plist /Library/OFX/Plugins/FadedBalancerMetalTest.ofx.bundle/Contents/PkgInfo 2>/dev/null || true
  sudo rm -f /Library/OFX/Plugins/FadedBalancerProMetal.ofx.bundle/Contents/Info.plist /Library/OFX/Plugins/FadedBalancerProMetal.ofx.bundle/Contents/PkgInfo 2>/dev/null || true
  sudo chmod -R 755 /Library/OFX/Plugins/FadedBalancerPro.ofx.bundle 2>/dev/null || true
  sudo chmod -R 755 /Library/OFX/Plugins/FadedBalancerMetalTest.ofx.bundle 2>/dev/null || true
  sudo chmod -R 755 /Library/OFX/Plugins/FadedBalancerProMetal.ofx.bundle 2>/dev/null || true
  exit 0
fi

/usr/bin/osascript <<APPLESCRIPT
set cpuPath to "$CPU_BUNDLE"
set gpuTestPath to "$GPU_TEST_BUNDLE"
set gpuFullPath to "$GPU_FULL_BUNDLE"
set dlg to display dialog "Install FadedBalancer plugins to /Library/OFX/Plugins?" with icon caution buttons {"Cancel","Install"} default button "Install"
if button returned of dlg is "Install" then
  do shell script "mkdir -p /Library/OFX/Plugins" with administrator privileges
  if cpuPath is not "" then
    if do shell script "test -d " & quoted form of cpuPath & " && echo 1 || echo 0" is "1" then
      do shell script "rm -rf /Library/OFX/Plugins/FadedBalancerPro.ofx.bundle && cp -R " & quoted form of cpuPath & " /Library/OFX/Plugins/ && rm -f /Library/OFX/Plugins/FadedBalancerPro.ofx.bundle/Contents/Info.plist /Library/OFX/Plugins/FadedBalancerPro.ofx.bundle/Contents/PkgInfo && chmod -R 755 /Library/OFX/Plugins/FadedBalancerPro.ofx.bundle" with administrator privileges
    end if
  end if
  if gpuTestPath is not "" then
    if do shell script "test -d " & quoted form of gpuTestPath & " && echo 1 || echo 0" is "1" then
      do shell script "rm -rf /Library/OFX/Plugins/FadedBalancerMetalTest.ofx.bundle && cp -R " & quoted form of gpuTestPath & " /Library/OFX/Plugins/ && rm -f /Library/OFX/Plugins/FadedBalancerMetalTest.ofx.bundle/Contents/Info.plist /Library/OFX/Plugins/FadedBalancerMetalTest.ofx.bundle/Contents/PkgInfo && chmod -R 755 /Library/OFX/Plugins/FadedBalancerMetalTest.ofx.bundle" with administrator privileges
    end if
  end if
  if gpuFullPath is not "" then
    if do shell script "test -d " & quoted form of gpuFullPath & " && echo 1 || echo 0" is "1" then
      do shell script "rm -rf /Library/OFX/Plugins/FadedBalancerProMetal.ofx.bundle && cp -R " & quoted form of gpuFullPath & " /Library/OFX/Plugins/ && rm -f /Library/OFX/Plugins/FadedBalancerProMetal.ofx.bundle/Contents/Info.plist /Library/OFX/Plugins/FadedBalancerProMetal.ofx.bundle/Contents/PkgInfo && chmod -R 755 /Library/OFX/Plugins/FadedBalancerProMetal.ofx.bundle" with administrator privileges
    end if
  end if
end if
APPLESCRIPT

echo "Installation flow completed (check /Library/OFX/Plugins)."

