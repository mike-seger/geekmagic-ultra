#!/usr/bin/env bash
# Upload a combined SmallTV Ultra firmware image through /update.
set -euo pipefail
cd "$(dirname "$0")"

usage() {
  cat >&2 <<EOF
Usage: $(basename "$0") <device-ip-or-host> [firmware.bin]

Uploads the newest dist/smalltv-ultra-alt-<version>.bin, or the given
combined firmware image (for example a stock restore .bin), to:
  http://<device-ip-or-host>/update

The host may include a port, and an http:// or https:// prefix is optional.
EOF
}

if [[ $# -eq 1 && ( "$1" == "-h" || "$1" == "--help" ) ]]; then
  usage
  exit 0
fi
if [[ $# -lt 1 || $# -gt 2 ]]; then
  usage
  exit 2
fi

HOST="$1"
IMAGE="${2:-}"
if [[ -z "$IMAGE" ]]; then
  IMAGE="$(python3 - <<'PY'
import glob, os
files = glob.glob("dist/smalltv-ultra-alt-*.bin")
print(max(files, key=os.path.getmtime) if files else "")
PY
)"
  if [[ -z "$IMAGE" ]]; then
    echo "error: no dist/smalltv-ultra-alt-*.bin found" >&2
    echo "build it first with ./scripts/build.sh" >&2
    exit 1
  fi
fi

if [[ ! -f "$IMAGE" ]]; then
  echo "error: firmware image not found: $IMAGE" >&2
  if [[ $# -lt 2 ]]; then
    echo "build it first with ./scripts/build.sh" >&2
  fi
  exit 1
fi

if ! python3 - "$IMAGE" <<'PY'
import sys

with open(sys.argv[1], "rb") as f:
    head = f.read(0x1001)
if len(head) <= 0x1000 or head[0] != 0xE9 or head[0x1000] != 0xE9:
    sys.exit(1)
PY
then
  echo "error: $IMAGE is not a combined eboot+app image (expected 0xE9 at 0x0 and 0x1000)" >&2
  echo "       use the combined file from dist/, not .pio/build/.../firmware.bin" >&2
  exit 1
fi

case "$HOST" in
  http://* | https://*) BASE="$HOST" ;;
  *) BASE="http://$HOST" ;;
esac
BASE="${BASE%/}"
URL="${BASE}/update"

if command -v md5 >/dev/null 2>&1 && md5 -q "$IMAGE" >/dev/null 2>&1; then
  MD5="$(md5 -q "$IMAGE")"
  SIZE="$(stat -f%z "$IMAGE")"
else
  MD5="$(md5sum "$IMAGE" | awk '{print $1}')"
  SIZE="$(stat -c%s "$IMAGE")"
fi

echo "Uploading $IMAGE ($SIZE bytes, MD5 $MD5)"
echo "  -> $URL"
echo "Keep the device powered until it has rebooted."

if ! RESPONSE="$(curl --fail --show-error --progress-bar --connect-timeout 10 --max-time 180 \
  -F "firmware=@${IMAGE}" "$URL")"; then
  echo >&2
  echo "error: upload request failed" >&2
  exit 1
fi

printf '%s\n' "$RESPONSE"
if printf '%s\n' "$RESPONSE" | grep -qiE 'fail|error|not enough|too (big|large)|invalid|reject'; then
  echo "error: device rejected the firmware" >&2
  exit 1
fi
echo "Upload accepted; device is rebooting."
