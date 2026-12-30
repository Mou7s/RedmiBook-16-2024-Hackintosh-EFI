#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
label=com.redmibook.lock-display-guard
domain="gui/$(id -u)"
plist="$HOME/Library/LaunchAgents/$label.plist"
base="$HOME/Library/Application Support/$label"
stop_agent() {
    if launchctl print "$domain/$label" >/dev/null 2>&1; then
        launchctl bootout "$domain/$label"
    fi
}
case "${1:-}" in
  install)
    mkdir -p "$base" "$(dirname "$plist")"
    tmp=$(mktemp -d "$base/build.XXXXXX")
    trap 'rm -f "$tmp/guard" "$tmp/agent.plist"; rmdir "$tmp"' EXIT
    clang -Wall -Wextra -Werror -O2 -fobjc-arc -framework Foundation -framework IOKit guard.m -o "$tmp/guard"
    agent="$tmp/agent.plist"
    plutil -create xml1 "$agent"
    plutil -insert Label -string "$label" "$agent"
    plutil -insert ProgramArguments -array "$agent"
    plutil -insert ProgramArguments.0 -string "$base/guard" "$agent"
    plutil -insert KeepAlive -bool true "$agent"
    plutil -insert LimitLoadToSessionType -string Aqua "$agent"
    plutil -lint "$agent"
    stop_agent
    mv "$tmp/guard" "$base/guard"
    mv "$agent" "$plist"
    launchctl bootstrap "$domain" "$plist"
    ;;
  uninstall)
    stop_agent
    rm -f "$plist" "$base/guard"
    if [[ -d "$base" ]]; then rmdir "$base"; fi
    ;;
  *) echo "Usage: $0 install|uninstall" >&2; exit 2 ;;
esac
