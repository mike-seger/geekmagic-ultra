#!/usr/bin/env bash
# Install the SmallTV Ultra alternative firmware (and its LittleFS assets).
#
# Default: flash the newest dist/smalltv-ultra-alt-*.bin through /update, wait
# for the reboot, then upload dist/offload/* (icons, fonts and .gz web artifacts).
set -euo pipefail
cd "$(dirname "$0")"

ASSET_REL=(
  apps/weather/icons/alt_icons.bin
  apps/common/fonts/AutomateRegular.vlw
  apps/common/fonts/AutomateLight.vlw
  apps/common/fonts/AutomataRegular.vlw
  apps/common/fonts/AutomataLight.vlw
  apps/common/fonts/Digital7Mono.vlw
  apps/common/index.html.gz
  apps/common/css/app.css.gz
  apps/common/js/overlay.js.gz
  apps/common/js/vlw-viewer.js.gz
  apps/common/js/help.js.gz
  apps/common/js/app.js.gz
  apps/common/tabs/device.html.gz
  apps/weather/js/icon-viewer.js.gz
  apps/weather/js/style-app.js.gz
  apps/weather/tabs/style.html.gz
  apps/weather/js/data-app.js.gz
  apps/weather/tabs/data.html.gz
  apps/common/js/general-app.js.gz
  apps/common/tabs/general.html.gz
  apps/common/js/preview-app.js.gz
  apps/common/tabs/preview.html.gz
  apps/finance/js/finance-app.js.gz
  apps/finance/tabs/finance.html.gz
  apps/finance/tabs/style.html.gz
)
ASSET_DST=(
  /apps/weather/icons/alt_icons.bin
  /apps/common/fonts/AutomateRegular.vlw
  /apps/common/fonts/AutomateLight.vlw
  /apps/common/fonts/AutomataRegular.vlw
  /apps/common/fonts/AutomataLight.vlw
  /apps/common/fonts/Digital7Mono.vlw
  /apps/common/index.html.gz
  /apps/common/css/app.css.gz
  /apps/common/js/overlay.js.gz
  /apps/common/js/vlw-viewer.js.gz
  /apps/common/js/help.js.gz
  /apps/common/js/app.js.gz
  /apps/common/tabs/device.html.gz
  /apps/weather/js/icon-viewer.js.gz
  /apps/weather/js/style-app.js.gz
  /apps/weather/tabs/style.html.gz
  /apps/weather/js/data-app.js.gz
  /apps/weather/tabs/data.html.gz
  /apps/common/js/general-app.js.gz
  /apps/common/tabs/general.html.gz
  /apps/common/js/preview-app.js.gz
  /apps/common/tabs/preview.html.gz
  /apps/finance/js/finance-app.js.gz
  /apps/finance/tabs/finance.html.gz
  /apps/finance/tabs/style.html.gz
)
LEGACY_NAMES=(
  alt_icons.bin
  AutomateRegular.vlw
  AutomateLight.vlw
  AutomataRegular.vlw
  AutomataLight.vlw
  Digital7Mono.vlw
)
LEGACY_WEB_PATHS=(
  index.html
  index.html.gz
  index.html.gt
  css
  js
  tabs
  icons
  fonts
  apps/weather/fonts
  apps/weather/style.json
  apps/weather/js/weather-app.js.gz
  apps/weather/tabs/weather.html.gz
  apps/weather/tabs/time.html.gz
  apps/common/js/apps-app.js.gz
  apps/common/tabs/apps.html.gz
)

usage() {
  cat >&2 <<'USAGE'
Usage: upload.sh <device-ip-or-host> [options] [firmware.bin]

Default (no firmware argument): flash the newest dist image, wait for the
reboot, then upload all LittleFS offload assets from dist/offload/ (icons,
apps/common and apps/weather .gz web artifacts/fonts/icons).

Options:
  --assets-only       do not flash; only upload the LittleFS assets
  --no-assets         flash firmware only (use for stock restore .bin files)
  --with-assets       with an explicit firmware argument, also upload assets
  --assets-dir DIR    asset directory (default: dist/offload)
  --no-regen          skip regenerating dist/offload before upload
  -h, --help          show this help

The host may include a port and an http:// or https:// prefix is optional.
USAGE
}

HOST=""
IMAGE=""
ASSETS_DIR="dist/offload"
ASSETS_ONLY=0
NO_ASSETS=0
FORCE_ASSETS=0
NO_REGEN=0

while [[ $# -gt 0 ]]; do
  case "$1" in
    -h | --help) usage; exit 0 ;;
    --assets-only) ASSETS_ONLY=1; shift ;;
    --no-assets) NO_ASSETS=1; shift ;;
    --with-assets) FORCE_ASSETS=1; shift ;;
    --no-regen) NO_REGEN=1; shift ;;
    --assets-dir)
      [[ $# -ge 2 ]] || { usage; exit 2; }
      ASSETS_DIR="$2"
      shift 2
      ;;
    -*) echo "error: unknown option: $1" >&2; usage; exit 2 ;;
    *)
      if [[ -z "$HOST" ]]; then
        HOST="$1"
      elif [[ -z "$IMAGE" ]]; then
        IMAGE="$1"
      else
        usage
        exit 2
      fi
      shift
      ;;
  esac
done

if [[ -z "$HOST" ]]; then
  usage
  exit 2
fi

cd "$(dirname "$0")"
if [[ "$ASSETS_DIR" != /* ]]; then
  ASSETS_DIR="$(pwd)/$ASSETS_DIR"
fi

DEFAULT_IMAGE=0
if [[ $ASSETS_ONLY -eq 0 && -z "$IMAGE" ]]; then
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
  DEFAULT_IMAGE=1
fi

if [[ $ASSETS_ONLY -eq 0 && ! -f "$IMAGE" ]]; then
  echo "error: firmware image not found: $IMAGE" >&2
  exit 1
fi

UPLOAD_ASSETS=0
if [[ $ASSETS_ONLY -eq 1 ]]; then
  UPLOAD_ASSETS=1
elif [[ $NO_ASSETS -eq 0 && ( $DEFAULT_IMAGE -eq 1 || $FORCE_ASSETS -eq 1 ) ]]; then
  UPLOAD_ASSETS=1
fi

if [[ $UPLOAD_ASSETS -eq 1 ]]; then
  if [[ $NO_REGEN -eq 0 && -f scripts/gen_offload_assets.py ]]; then
    if python3 -c 'import PIL' >/dev/null 2>&1; then
      echo "Generating LittleFS offload assets..."
      if ! python3 scripts/gen_offload_assets.py; then
        echo "warning: asset generation failed; using existing $ASSETS_DIR" >&2
      fi
    else
      echo "warning: Pillow not available; using existing $ASSETS_DIR" >&2
    fi
  fi
  for rel in "${ASSET_REL[@]}"; do
    if [[ ! -f "$ASSETS_DIR/$rel" ]]; then
      echo "error: missing asset: $ASSETS_DIR/$rel" >&2
      echo "run: python3 scripts/gen_offload_assets.py" >&2
      exit 1
    fi
  done
fi

if [[ $ASSETS_ONLY -eq 0 ]]; then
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
fi

case "$HOST" in
  http://* | https://*) BASE="$HOST" ;;
  *) BASE="http://$HOST" ;;
esac
BASE="${BASE%/}"

file_md5() {
  if command -v md5 >/dev/null 2>&1 && md5 -q "$1" >/dev/null 2>&1; then
    md5 -q "$1"
  else
    md5sum "$1" | awk '{print $1}'
  fi
}

file_size() {
  if stat -f%z "$1" >/dev/null 2>&1; then
    stat -f%z "$1"
  else
    stat -c%s "$1"
  fi
}

json_field() {
  python3 -c 'import json, sys
try:
    print(json.load(sys.stdin).get(sys.argv[1], ""))
except Exception:
    print("")' "$1"
}

upload_assets() {
  echo "Uploading LittleFS assets from $ASSETS_DIR"
  for i in "${!ASSET_REL[@]}"; do
    local rel="${ASSET_REL[$i]}"
    local dst="${ASSET_DST[$i]}"
    local file="$ASSETS_DIR/$rel"
    local size enc url response
    size="$(file_size "$file")"
    enc="${dst//\//%2F}"
    url="$BASE/api/files/upload?path=${enc}&install=1"
    printf '  %-26s %7s bytes ... ' "$dst" "$size"
    if ! response="$(curl --fail --show-error --silent --connect-timeout 10 --max-time 120 \
      -F "file=@${file}" "$url")"; then
      echo "FAILED"
      echo "error: upload failed for $dst" >&2
      return 1
    fi
    if [[ "$response" != "Uploaded" ]]; then
      echo "FAILED"
      echo "error: $dst: $response" >&2
      return 1
    fi
    echo "OK"
  done

  echo "Verifying LittleFS asset files..."
  if ! BASE="$BASE" ASSETS_DIR="$ASSETS_DIR" EXPECTED_REL="${ASSET_REL[*]}" \
    EXPECTED_DST="${ASSET_DST[*]}" python3 - <<'PY'
import json, os, sys, urllib.parse, urllib.request
base = os.environ["BASE"].rstrip("/")
asset_dir = os.environ["ASSETS_DIR"]
rels = os.environ["EXPECTED_REL"].split()
dsts = os.environ["EXPECTED_DST"].split()
by_dir = {}

def list_dir(path):
    if path not in by_dir:
        url = base + "/api/files?path=" + urllib.parse.quote(path, safe="")
        with urllib.request.urlopen(url, timeout=30) as r:
            by_dir[path] = json.load(r)
    return {e.get("n"): e for e in by_dir[path].get("e", [])}

missing = []
for rel, dst in zip(rels, dsts):
    folder, name = dst.rsplit("/", 1)
    want = os.path.getsize(os.path.join(asset_dir, rel))
    got = list_dir(folder).get(name)
    if not got or got.get("s") != want:
        missing.append(dst)
if missing:
    print("error: LittleFS verification failed for: " + ", ".join(missing), file=sys.stderr)
    sys.exit(1)
list_dir("/")
root_data = by_dir["/"]
print(f"Verified {len(dsts)} assets; LittleFS used {root_data.get('u', 0)} bytes, free {root_data.get('f', 0)} bytes.")
PY
  then
    echo "error: could not verify LittleFS assets" >&2
    return 1
  fi

  echo "Cleaning legacy root asset copies (if present)..."
  local name code
  for name in "${LEGACY_NAMES[@]}"; do
    code="$(curl --silent --output /dev/null --write-out '%{http_code}' \
      --connect-timeout 10 --max-time 30 -X POST \
      -H 'Content-Type: application/x-www-form-urlencoded' \
      --data "op=delete&path=%2F${name}" "$BASE/api/files" || true)"
    if [[ "$code" == "200" ]]; then
      echo "  removed /$name"
    elif [[ "$code" != "404" && "$code" != "000" ]]; then
      echo "  warning: could not remove /$name (HTTP $code)" >&2
    fi
  done
  local rel
  for rel in "${LEGACY_WEB_PATHS[@]}"; do
    code="$(curl --silent --output /dev/null --write-out '%{http_code}' \
      --connect-timeout 10 --max-time 30 -X POST \
      -H 'Content-Type: application/x-www-form-urlencoded' \
      --data-urlencode 'op=delete' --data-urlencode "path=/$rel" "$BASE/api/files" || true)"
    if [[ "$code" == "200" ]]; then
      echo "  removed /$rel"
    elif [[ "$code" != "404" && "$code" != "000" ]]; then
      echo "  warning: could not remove /$rel (HTTP $code)" >&2
    fi
  done
}

OLD_VER=""
OLD_STATUS="$(curl --fail --show-error --silent --connect-timeout 5 --max-time 5 \
  "$BASE/api/status" 2>/dev/null || true)"
if [[ -n "$OLD_STATUS" ]]; then
  OLD_VER="$(printf '%s' "$OLD_STATUS" | json_field ver)"
fi

if [[ $ASSETS_ONLY -eq 0 ]]; then
  URL="$BASE/update"
  MD5="$(file_md5 "$IMAGE")"
  SIZE="$(file_size "$IMAGE")"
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
fi

if [[ $UPLOAD_ASSETS -eq 1 ]]; then
  if [[ $ASSETS_ONLY -eq 0 ]]; then
    EXPECTED_VER="$(python3 - "$IMAGE" <<'PY'
import os, re, sys
b = os.path.basename(sys.argv[1])
m = re.match(r"smalltv-ultra-alt-([0-9]{4}-[0-9]{2}-[0-9]{2}) ([0-9]{2})_([0-9]{2})\.bin$", b)
print(f"{m.group(1)} {m.group(2)}:{m.group(3)}" if m else "")
PY
)"
    echo "Waiting for the rebooted firmware..."
    READY=0
    if [[ -n "$EXPECTED_VER" && "$EXPECTED_VER" == "$OLD_VER" ]]; then
      sleep 5
      if curl --fail --show-error --silent --connect-timeout 2 --max-time 3 \
        "$BASE/api/files?path=/" >/dev/null 2>&1; then
        READY=1
      fi
    else
      DEADLINE=$((SECONDS + 90))
      while (( SECONDS < DEADLINE )); do
        STATUS="$(curl --fail --show-error --silent --connect-timeout 2 --max-time 2 \
          "$BASE/api/status" 2>/dev/null || true)"
        if [[ -n "$STATUS" ]]; then
          CUR_VER="$(printf '%s' "$STATUS" | json_field ver)"
          if [[ -n "$EXPECTED_VER" ]]; then
            if [[ "$CUR_VER" == "$EXPECTED_VER" ]]; then
              READY=1
              break
            fi
          elif curl --fail --show-error --silent --connect-timeout 2 --max-time 2 \
            "$BASE/api/files?path=/" >/dev/null 2>&1; then
            READY=1
            break
          fi
        fi
        sleep 1
      done
    fi
    if [[ $READY -ne 1 ]]; then
      echo "error: device did not come back with the expected firmware" >&2
      exit 1
    fi
    echo "Device is back."
  else
    if ! curl --fail --show-error --silent --connect-timeout 3 --max-time 5 \
      "$BASE/api/files?path=/" >/dev/null 2>&1; then
      echo "error: device file manager is unavailable (flash the new firmware first)" >&2
      exit 1
    fi
  fi

  upload_assets
  echo "Installation complete."
else
  echo "Firmware-only upload complete."
fi
