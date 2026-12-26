#!/bin/sh
# Local-only transport and subscription fixtures. Run serially after verify.sh.
set -eu
cd "$(dirname "$0")/.."
export CARGO_NET_OFFLINE=true
python3 scripts/subscription.py --batch
python3 scripts/transports.py
cargo build --locked --offline --examples
dir="${CARGO_TARGET_DIR:-target}/debug/examples"
python3 scripts/subscription.py "$dir/subscription"
python3 scripts/loopback.py "$dir/loopback"
