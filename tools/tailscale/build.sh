#!/bin/sh
# Builds the small Tailscale program for the Kindle: client and daemon in one file, with only what is used here.
#   sh tools/tailscale/build.sh [OUTDIR]       (needs Docker; writes OUTDIR/combined and OUTDIR/LICENSE)
# The source is Tailscale's own module, unchanged (BSD-3-Clause, the license is written next to the program).
set -eu
VERSION=1.106.6
GO=golang:1.27
ADD=cli,iptables,osrouter,dns,nattraversal,udptransport,portmapper,useexitnode,useroutes,health,ipnbus,unixsocketidentity
OUT=${1:-./tailscale-kindle}
mkdir -p "$OUT"
docker run --rm -i -v pumpkin-go:/go -e VERSION=$VERSION -e ADD=$ADD $GO sh -s > "$OUT/build.tar" <<'IN'
set -eu
export GOFLAGS=-modcacherw GOTELEMETRY=off GOTOOLCHAIN=auto
mkdir -p /tmp/m && cd /tmp/m && go mod init slim >/dev/null 2>&1
dir=$(go mod download -json tailscale.com@v$VERSION | sed -n 's/.*"Dir": "\(.*\)",/\1/p')
cd "$dir"
tags=$(go run ./cmd/featuretags --min --add="$ADD")
mkdir /tmp/out
CGO_ENABLED=0 GOOS=linux GOARCH=arm GOARM=7 go build -trimpath -tags "$tags" \
  -ldflags="-s -w -X tailscale.com/version.longStamp=$VERSION -X tailscale.com/version.shortStamp=$VERSION" \
  -o /tmp/out/combined ./cmd/tailscaled
cp LICENSE /tmp/out/
tar cf - -C /tmp/out combined LICENSE
IN
tar xf "$OUT/build.tar" -C "$OUT" && rm "$OUT/build.tar"
# what the Kindle's app downloads (its sha256 is in pumpkinos-kindle/tailscale.sh)
gzip -9 -n -c "$OUT/combined" > "$OUT/tailscale-kindle-$VERSION.gz"
ls -l "$OUT"; shasum -a 256 "$OUT/tailscale-kindle-$VERSION.gz"
