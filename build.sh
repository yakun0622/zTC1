#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")" && pwd)"
REL_DIR="$ROOT_DIR/release"
mkdir -p "$REL_DIR"

print_md5() {
  if command -v md5 >/dev/null 2>&1; then
    md5 "$@"
  elif command -v md5sum >/dev/null 2>&1; then
    md5sum "$@"
  fi
}

build_tc1() {
  local VERSION
  VERSION="$(sed -n 's/^#define VERSION "\([^"]*\)"/\1/p' "$ROOT_DIR/TC1/main.h")"
  if [ -z "$VERSION" ]; then
    echo "ERROR: Cannot read VERSION from TC1/main.h" >&2
    exit 1
  fi

  echo "==> [TC1] Packing Web UI ($VERSION)..."
  (cd "$ROOT_DIR/TC1/http_server" && python3 test.py)

  echo "==> [TC1] Building TC1@MK3031@moc ($VERSION)..."
  docker run --rm --platform=linux/amd64 \
    -v "$ROOT_DIR:/workdir" \
    mico-builder:v1.1 \
    mico make TC1@MK3031@moc total

  local BIN_DIR="$ROOT_DIR/build/TC1@MK3031@moc/binary"
  local ALL_OUT="$REL_DIR/firmware-tc1-${VERSION}.all.bin"
  local OTA_OUT="$REL_DIR/firmware-tc1-${VERSION}.ota.bin"

  cp "$BIN_DIR/TC1@MK3031@moc.all.bin" "$ALL_OUT"
  cp "$BIN_DIR/TC1@MK3031@moc.ota.bin" "$OTA_OUT"
  cp "$BIN_DIR/TC1@MK3031@moc.ota.bin" "$BIN_DIR/ota.bin"

  echo "==> [TC1] Done:"
  ls -lh "$ALL_OUT" "$OTA_OUT"
  print_md5 "$ALL_OUT" "$OTA_OUT"
}

build_s7() {
  local PIO_BIN=""
  if command -v pio >/dev/null 2>&1; then
    PIO_BIN="pio"
  elif [ -x "$HOME/.pio-venv/bin/pio" ]; then
    PIO_BIN="$HOME/.pio-venv/bin/pio"
  else
    echo "ERROR: PlatformIO (pio) not found. Install via: python3 -m venv ~/.pio-venv && ~/.pio-venv/bin/pip install platformio" >&2
    exit 1
  fi

  local VERSION
  VERSION="$(sed -n 's/^#define FW_VERSION "\([^"]*\)"/\1/p' "$ROOT_DIR/S7/src/main.cpp")"
  if [ -z "$VERSION" ]; then
    echo "ERROR: Cannot read FW_VERSION from S7/src/main.cpp" >&2
    exit 1
  fi

  echo "==> [S7] Building Phicomm S7 (v${VERSION})..."
  (cd "$ROOT_DIR/S7" && "$PIO_BIN" run -e s7_esp8266_1m)

  local BIN_OUT="$REL_DIR/firmware-s7-v${VERSION}.bin"
  cp "$ROOT_DIR/S7/.pio/build/s7_esp8266_1m/firmware.bin" "$BIN_OUT"

  echo "==> [S7] Done:"
  ls -lh "$BIN_OUT"
  print_md5 "$BIN_OUT"
}

TARGET="${1:-all}"
case "$TARGET" in
  tc1) build_tc1 ;;
  s7)  build_s7 ;;
  all) build_tc1 && build_s7 ;;
  *)
    echo "Usage: $0 [tc1|s7|all]" >&2
    exit 1
    ;;
esac
