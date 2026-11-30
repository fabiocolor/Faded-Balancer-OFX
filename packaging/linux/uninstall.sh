#!/usr/bin/env bash
set -euo pipefail

TARGET_DIR="${OFX_INSTALL_DIR:-/usr/OFX/Plugins}"
BUNDLE_DST="${TARGET_DIR}/FadedBalancerPro.ofx.bundle"

run_priv() {
  if [ "$(id -u)" -eq 0 ]; then
    "$@"
  else
    sudo "$@"
  fi
}

if [ ! -e "${BUNDLE_DST}" ]; then
  echo "Faded Balancer Pro is not installed at ${BUNDLE_DST}."
  exit 0
fi

echo "Removing ${BUNDLE_DST}..."
run_priv rm -rf "${BUNDLE_DST}"
echo "Uninstalled Faded Balancer Pro."
