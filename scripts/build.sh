#!/usr/bin/env bash
# Build the SmallTV Ultra alternative firmware and copy the combined image to dist/.
#
# The output is a complete ESP8266 flash image in the same layout as the stock
# GeekMagic .bin files: eboot bootloader at 0x0 + application at 0x1000.
set -euo pipefail
cd "$(dirname "$0")/.."

PIO="${PIO:-$HOME/.platformio/penv/bin/pio}"
if [[ ! -x "$PIO" ]]; then
  PIO="pio"
fi

VERSION="${ALT_FW_VERSION:-$(date '+%Y-%m-%d %H:%M')}"
export ALT_FW_VERSION="$VERSION"
FILE_VERSION="${VERSION//:/_}"

"$PIO" run

SRC=".pio/build/smalltv-ultra/firmware.bin"
mkdir -p dist
OUT="dist/smalltv-ultra-alt-${FILE_VERSION}.bin"
cp "$SRC" "$OUT"

if command -v md5 >/dev/null 2>&1 && md5 -q "$OUT" >/dev/null 2>&1; then
  MD5="$(md5 -q "$OUT")"
  SIZE="$(stat -f%z "$OUT")"
else
  MD5="$(md5sum "$OUT" | awk '{print $1}')"
  SIZE="$(stat -c%s "$OUT")"
fi

python3 - "$OUT" "$SIZE" "$MD5" <<'PY'
import sys
path, size, md5 = sys.argv[1], int(sys.argv[2]), sys.argv[3]
data = open(path, "rb").read()
assert data[0] == 0xE9, "missing eboot image header at 0x0"
assert data[0x1000] == 0xE9, "missing app image header at 0x1000"
rounded = (size + 4095) & ~4095
# Stock Ultra-V9.0.50 app size determines the /update staging space (1 MB area).
stock_limit = 0x100000 - ((505200 - 4096 + 4095) & ~4095)
print(f"image: {path}")
print(f"size:  {size} bytes ({size / 1024:.1f} KB), eboot+app layout OK")
print(f"md5:   {md5}")
print(f"stock V9.0.50 /update space: {stock_limit} bytes -> {'fits' if size <= stock_limit else 'TOO BIG (use the jailbreak bridge)'}")
print(f"self-OTA max next image: {0x100000 - rounded - 0x1000} bytes")
PY
