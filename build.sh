#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")" && pwd)"
VERSION="$(sed -n 's/^#define VERSION "\([^"]*\)"/\1/p' "$ROOT_DIR/TC1/main.h")"
if [ -z "$VERSION" ]; then
  echo "ERROR: Cannot read VERSION from TC1/main.h" >&2
  exit 1
fi

echo "==> Packing Web UI (version: $VERSION)..."
(cd "$ROOT_DIR/TC1/http_server" && python3 test.py)

echo "==> Building firmware TC1@MK3031@moc ($VERSION)..."
docker run --rm --platform=linux/amd64 \
  -v "$ROOT_DIR:/workdir" \
  mico-builder:v1.1 \
  mico make TC1@MK3031@moc total

BIN_DIR="$ROOT_DIR/build/TC1@MK3031@moc/binary"
REL_DIR="$ROOT_DIR/release"
mkdir -p "$REL_DIR"

ALL_OUT="$REL_DIR/firmware-${VERSION}.all.bin"
OTA_OUT="$REL_DIR/firmware-${VERSION}.ota.bin"

cp "$BIN_DIR/TC1@MK3031@moc.all.bin" "$ALL_OUT"
cp "$BIN_DIR/TC1@MK3031@moc.ota.bin" "$OTA_OUT"
cp "$BIN_DIR/TC1@MK3031@moc.ota.bin" "$BIN_DIR/ota.bin"

echo "==> Done! Release binaries:"
ls -lh "$ALL_OUT" "$OTA_OUT"
if command -v md5 >/dev/null 2>&1; then
  md5 "$ALL_OUT" "$OTA_OUT"
elif command -v md5sum >/dev/null 2>&1; then
  md5sum "$ALL_OUT" "$OTA_OUT"
fi
