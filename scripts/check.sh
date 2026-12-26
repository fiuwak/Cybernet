#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
scripts/verify.sh
scripts/verify-loopback.sh
python3 scripts/test_ip.py
cargo test --locked --test network -- --ignored --test-threads=1
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
c++ -std=c++20 -fPIC tests/chain_ui.cpp $(pkg-config --cflags --libs Qt6Widgets) -o "$tmp/chain_ui"
QT_QPA_PLATFORM=offscreen "$tmp/chain_ui"
c++ -std=c++17 -fPIC tests/visual.cpp $(pkg-config --cflags --libs Qt6Gui) -o "$tmp/visual"
"$tmp/visual"
c++ -std=c++17 -fPIC tests/effects.cpp $(pkg-config --cflags --libs Qt6Widgets) -o "$tmp/effects"
QT_QPA_PLATFORM=offscreen "$tmp/effects"
