#!/bin/sh
# Local integration tests only. Requires Qt 6, sing-box, curl, OpenSSL and Python.
set -eu
cd "$(dirname "$0")/.."
cargo fmt --check
cargo clippy --locked --workspace --all-targets -- -D warnings
cargo test --locked --workspace
cargo test --locked --bin cybernet timer_cycle -- --ignored
cargo test --locked --test chain --test apps --test policy --test sites -- --include-ignored --test-threads=1
cargo test --locked --test filters -- --include-ignored --skip catalog --test-threads=1
python3 scripts/standby.py
python3 scripts/test_latency.py
