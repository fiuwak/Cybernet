#!/bin/sh
set -eu
dir="${XDG_CONFIG_HOME:-$HOME/.config}/autostart"
case "${1:-}" in
 on) install -Dm644 "$HOME/.local/share/applications/cybernet.desktop" "$dir/cybernet.desktop" ;;
 off) rm -f "$dir/cybernet.desktop" ;;
 *) echo "autostart.sh on|off" >&2;exit 1;;
esac
