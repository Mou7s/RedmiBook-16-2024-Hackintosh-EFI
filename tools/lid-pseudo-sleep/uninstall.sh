#!/usr/bin/env bash
set -euo pipefail

if [[ "${EUID}" -ne 0 ]]; then
  echo "Please run with sudo: sudo $0 [--purge]" >&2
  exit 1
fi

PURGE=0
if [[ "${1:-}" == "--purge" ]]; then
  PURGE=1
fi

LABEL="com.redmibook.lid-pseudo-sleep"
LIBEXEC_DIR="/usr/local/libexec/lid-pseudo-sleep"
BIN_DEST="${LIBEXEC_DIR}/lid-pseudo-sleep"
PLIST_DEST="/Library/LaunchDaemons/${LABEL}.plist"
STATE_FILE="/var/run/lid-pseudo-sleep.state"

# Stop daemon cleanly (SIGTERM triggers restore of epp/pl1_w).
launchctl bootout "system/${LABEL}" >/dev/null 2>&1 || true
sleep 1

# Fallback restore if state file is still present.
if [[ -f "${STATE_FILE}" && -x "${BIN_DEST}" ]]; then
  "${BIN_DEST}" --restore || true
fi

rm -f "${PLIST_DEST}"
rm -rf "${LIBEXEC_DIR}"

if [[ "${PURGE}" -eq 1 ]]; then
  rm -f /var/log/lid-pseudo-sleep.log /var/log/lid-pseudo-sleep.log.1 \
        /var/log/lid-pseudo-sleep.out.log /var/log/lid-pseudo-sleep.err.log \
        "${STATE_FILE}"
  echo "Removed ${LABEL} and logs."
else
  echo "Uninstalled ${LABEL}."
  echo "Logs preserved under /var/log/lid-pseudo-sleep*.log (pass --purge to remove)."
fi
