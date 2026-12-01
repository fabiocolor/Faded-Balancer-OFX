#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUNDLE_SRC="${SCRIPT_DIR}/FadedBalancerPro.ofx.bundle"
TARGET_DIR="${OFX_INSTALL_DIR:-/usr/OFX/Plugins}"
BUNDLE_DST="${TARGET_DIR}/FadedBalancerPro.ofx.bundle"

if [ ! -d "${BUNDLE_SRC}" ]; then
  echo "Error: FadedBalancerPro.ofx.bundle not found next to install.sh." >&2
  exit 1
fi

needs_sudo() {
  if [ "$(id -u)" -eq 0 ]; then
    return 1
  fi
  local check="${TARGET_DIR}"
  while [ ! -e "${check}" ] && [ "${check}" != "/" ]; do
    check="$(dirname "${check}")"
  done
  [ ! -w "${check}" ]
}

run_priv() {
  if needs_sudo; then
    sudo "$@"
  else
    "$@"
  fi
}

echo "Installing Faded Balancer Pro to ${BUNDLE_DST}..."
run_priv mkdir -p "${TARGET_DIR}"
run_priv rm -rf "${BUNDLE_DST}"
run_priv cp -R "${BUNDLE_SRC}" "${BUNDLE_DST}"
run_priv chmod -R a+rX "${BUNDLE_DST}"

echo "Installed successfully to ${BUNDLE_DST}."
echo "Restart DaVinci Resolve, Nuke, Natron, or your OFX host to use Faded Balancer Pro."
