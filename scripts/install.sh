#!/bin/sh
# Install the desktop client into the current user's home. No root privileges.
set -eu
cd "$(dirname "$0")/.."
prefix="${HOME}/.local"
dest="$prefix/lib/cybernet"
bin="${CYBERNET_BINARY:-target/release/cybernet}"
if [ -f bin/cybernet ]; then bin=bin/cybernet; fi
if [ ! -x "$bin" ]; then echo "Build with cargo build --release first" >&2; exit 1; fi
case "$HOME" in *\"*|*\$*|*\%*|*\`*|*\\*) echo "Unsupported desktop entry path" >&2; exit 1;; esac
install -d "$dest" "$prefix/bin" "$prefix/share/applications" "$prefix/share/icons/hicolor/scalable/apps"
case "${1:-}" in
 --fetch-core|--archive)
  version=1.14.9
  archive=sing-box-$version-linux-amd64.tar.gz
  tmp=$(mktemp -d)
  trap 'rm -f "$tmp/core.tgz" "$tmp/sing-box" "$tmp/LICENSE" && rmdir "$tmp"' EXIT
  if [ "$1" = --archive ]; then cp "$2" "$tmp/core.tgz"; else
    curl -q --proto '=https' --proto-redir '=https' -fLsS --max-time 180 "https://github.com/SagerNet/sing-box/releases/download/v$version/$archive" -o "$tmp/core.tgz"
  fi
  echo "24cadd90f6907ea0c5786a7dd61a3bfc1aa6b6fd0c4455fcf8737b57f6018f33  $tmp/core.tgz" | sha256sum -c -
  tar -xzf "$tmp/core.tgz" -C "$tmp" --strip-components=1 "sing-box-$version-linux-amd64/sing-box" "sing-box-$version-linux-amd64/LICENSE"
  install -m755 "$tmp/sing-box" "$dest/sing-box"
  install -m644 "$tmp/LICENSE" "$dest/sing-box.LICENSE"
  ;;
 "")
  if [ -f bin/sing-box ];then
    echo 'ec75eb0a582960d8540826ae3307af477bd9e52f054ac2897e4f7d3b0514e87e  bin/sing-box' | sha256sum -c -
    install -m755 bin/sing-box "$dest/sing-box"
    install -m644 docs/core-notices/GPL-3 "$dest/sing-box.GPL-3"
    install -m644 docs/core-notices/sing-box.LICENSE "$dest/sing-box.LICENSE"
  elif [ ! -x "$dest/sing-box" ];then
    command -v sing-box >/dev/null || { echo "Install sing-box 1.14.9 or use --fetch-core" >&2;exit 1; }
  fi;;
 *) echo "install.sh [--fetch-core | --archive /absolute/path/to/core.tar.gz]" >&2;exit 1;;
esac
install -m755 "$bin" "$dest/cybernet"
install -m644 assets/cybernet.svg "$prefix/share/icons/hicolor/scalable/apps/cybernet.svg"
cat > "$prefix/bin/cybernet" <<'LAUNCH'
#!/bin/sh
export PATH="$HOME/.local/lib/cybernet:$PATH"
exec "$HOME/.local/lib/cybernet/cybernet" "$@"
LAUNCH
chmod 755 "$prefix/bin/cybernet"
cat >"$prefix/share/applications/cybernet.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=CyberNet
Exec="$prefix/bin/cybernet"
Icon=cybernet
Categories=Network;Security;
Terminal=false
StartupWMClass=CyberNet
DESKTOP
echo "Installed $prefix/bin/cybernet"
