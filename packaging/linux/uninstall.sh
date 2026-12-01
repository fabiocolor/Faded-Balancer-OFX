#!/usr/bin/env bash
set -euo pipefail

TARGET_DIR="${OFX_INSTALL_DIR:-/usr/OFX/Plugins}"
BUNDLE_DST="${TARGET_DIR}/FadedBalancerPro.ofx.bundle"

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

if [ ! -e "${BUNDLE_DST}" ]; then
  echo "Faded Balancer Pro is not installed at ${BUNDLE_DST}."
  exit 0
fi

echo "Removing ${BUNDLE_DST}..."
run_priv rm -rf "${BUNDLE_DST}"
echo "Uninstalled Faded Balancer Pro."
