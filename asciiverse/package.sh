#!/bin/sh
# Packs horizon for av: dist/horizon-<target>.tar.gz (.zip
# for Windows) with the binary LICENSE (MIT), Readme.md and PATCHES.md.
#
#   asciiverse/package.sh x86_64-unknown-linux-musl
set -eu
cd "$(dirname "$0")/.."
target="$1"
case "$target" in *windows*) exe=.exe ;; *) exe= ;; esac
stage=stage/horizon
rm -rf "$stage" && mkdir -p "$stage" dist
cp "out/horizon$exe" License.md Readme.md PATCHES.md "$stage/"
if [ -n "$exe" ]; then
	(cd "$stage" && zip -qr "../../dist/horizon-$target.zip" .)
else
	tar -czf "dist/horizon-$target.tar.gz" -C "$stage" .
fi
ls dist
