#!/usr/bin/env bash
set -euo pipefail

if [[ "${EUID}" -ne 0 ]]; then
  echo "Please run with sudo: sudo $0" >&2
  exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
LABEL="com.redmibook.lid-pseudo-sleep"
LIBEXEC_DIR="/usr/local/libexec/lid-pseudo-sleep"
BIN_SRC="${SCRIPT_DIR}/lid-pseudo-sleep"
BIN_DEST="${LIBEXEC_DIR}/lid-pseudo-sleep"
PLIST_DEST="/Library/LaunchDaemons/${LABEL}.plist"

if [[ ! -x "${BIN_SRC}" ]]; then
  echo "Building lid-pseudo-sleep..."
  clang -O2 -Wall -Wextra -Werror \
    -framework IOKit -framework CoreFoundation \
    -o "${BIN_SRC}" "${SCRIPT_DIR}/lid-pseudo-sleep.c"
fi

install -d -m 0755 -o root -g wheel "${LIBEXEC_DIR}"
install -m 0755 -o root -g wheel "${BIN_SRC}" "${BIN_DEST}"
install -m 0644 -o root -g wheel "${SCRIPT_DIR}/${LABEL}.plist" "${PLIST_DEST}"

launchctl bootout "system/${LABEL}" >/dev/null 2>&1 || true
launchctl bootstrap system "${PLIST_DEST}"
launchctl enable "system/${LABEL}" >/dev/null 2>&1 || true
launchctl kickstart -k "system/${LABEL}" >/dev/null 2>&1 || true

echo "Installed and started ${LABEL}."
echo "Check status : ${BIN_DEST} --status"
echo "View log     : tail -f /var/log/lid-pseudo-sleep.log"
