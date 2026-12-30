#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"

label="com.redmibook.location-sync"
plist="/Library/LaunchDaemons/${label}.plist"
base="/Library/Application Support/${label}"
script="${base}/location_sync.py"
watcher="${base}/watcher"
log_file="/var/log/${label}.log"

require_root() {
    if [[ "$(id -u)" -ne 0 ]]; then
        echo "Please run with sudo: sudo $0 $*" >&2
        exit 1
    fi
}

stop_daemon() {
    if launchctl print "system/${label}" >/dev/null 2>&1; then
        launchctl bootout "system/${label}" || true
    fi
}

case "${1:-}" in
  install)
    require_root "$@"
    mkdir -p "$base"
    tmp="$(mktemp -d /tmp/location-sync.XXXXXX)"
    trap 'rm -rf "$tmp"' EXIT

    clang -Wall -Wextra -Werror -O2 -fobjc-arc \
        -framework Foundation -framework IOKit -framework Network \
        watcher.m -o "$tmp/watcher"

    plutil -create xml1 "$tmp/daemon.plist"
    plutil -insert Label -string "$label" "$tmp/daemon.plist"
    plutil -insert ProgramArguments -array "$tmp/daemon.plist"
    plutil -insert ProgramArguments.0 -string "$watcher" "$tmp/daemon.plist"
    plutil -insert ProgramArguments.1 -string "$script" "$tmp/daemon.plist"
    plutil -insert RunAtLoad -bool true "$tmp/daemon.plist"
    plutil -insert KeepAlive -bool true "$tmp/daemon.plist"
    plutil -insert StandardOutPath -string "$log_file" "$tmp/daemon.plist"
    plutil -insert StandardErrorPath -string "$log_file" "$tmp/daemon.plist"
    plutil -lint "$tmp/daemon.plist"

    stop_daemon
    install -m 0755 -o root -g wheel location_sync.py "$script"
    install -m 0755 -o root -g wheel "$tmp/watcher" "$watcher"
    install -m 0644 -o root -g wheel "$tmp/daemon.plist" "$plist"
    launchctl bootstrap system "$plist"

    # Let MapKit apps (Maps, Find My, etc.) skip the Wi-Fi power check under itlwm.
    if [[ -n "${SUDO_USER:-}" && "${SUDO_USER}" != "root" ]]; then
        sudo -u "$SUDO_USER" defaults write -g MapsIgnoreDisabledWifi -bool true
    else
        defaults write -g MapsIgnoreDisabledWifi -bool true
    fi

    echo "Installed and started ${label} (event-driven: boot + network-up + display wake + screen unlock)."
    echo "Enabled global MapsIgnoreDisabledWifi for MapKit apps."
    echo "Log: ${log_file}"
    ;;
  uninstall)
    require_root "$@"
    stop_daemon
    if [[ -x "$script" ]]; then
        /usr/bin/python3 "$script" reset || true
    fi
    rm -f "$plist" "$script" "$watcher"
    rmdir "$base" 2>/dev/null || true
    if [[ -n "${SUDO_USER:-}" && "${SUDO_USER}" != "root" ]]; then
        sudo -u "$SUDO_USER" defaults delete -g MapsIgnoreDisabledWifi >/dev/null 2>&1 || true
    else
        defaults delete -g MapsIgnoreDisabledWifi >/dev/null 2>&1 || true
    fi
    echo "Uninstalled ${label} and restored original locationd preferences."
    ;;
  status)
    launchctl print "system/${label}" 2>&1 | head -n 25 || echo "Not loaded."
    if [[ -f "$log_file" ]]; then
        echo "--- Recent log ---"
        tail -n 15 "$log_file"
    fi
    ;;
  *)
    echo "Usage: sudo $0 install|uninstall | $0 status" >&2
    exit 2
    ;;
esac
