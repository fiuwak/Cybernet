#!/bin/sh
# Build the independent GPL-3.0-or-later core from the pinned upstream module.
set -eu
export CGO_ENABLED=0
module=github.com/sagernet/sing-box@v1.14.9
out="$PWD/sing-box"
src=$(go mod download -json "$module" | python3 -c '
import sys,json
v=json.load(sys.stdin)
if v.get("Sum") != "h1:q/CkUtdghc6I6zhb4NGQJXKgh/xxFS4iYZkCjvinzsI=": raise SystemExit("sing-box module checksum mismatch")
print(v["Dir"])')
cd "$src"
go build -buildvcs=false -mod=readonly -trimpath \
 -tags 'with_gvisor,with_quic,with_wireguard,with_utls,with_clash_api,badlinkname,tfogo_checklinkname0' \
 -ldflags '-s -w -checklinkname=0 -X github.com/sagernet/sing-box/constant.Version=1.14.9' \
 -o "$out" ./cmd/sing-box
"$out" version
