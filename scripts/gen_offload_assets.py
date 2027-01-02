#!/usr/bin/env python3
"""Generate the LittleFS asset files used by the firmware.

Outputs to dist/offload/:
  - apps/weather/icons/alt_icons.bin       : weather icon RLE table (magic AIC1)
  - apps/common/fonts/<Font>.vlw            : Automate/Automata/Digital7Mono VLW fonts
  - apps/common/index.html.gz              : gzip-compressed web UI shell
  - apps/common/css/app.css.gz             : gzip-compressed common web UI styles
  - apps/common/js/overlay.js.gz           : overlay helper
  - apps/common/js/vlw-viewer.js.gz        : VLW preview renderer
  - apps/common/js/help.js.gz              : help overlay content
  - apps/common/js/app.js.gz               : common web UI logic
  - apps/common/tabs/device.html.gz        : Device/status tab fragment
  - apps/weather/js/icon-viewer.js.gz      : AIC1 alt_icons.bin viewer
  - apps/common/js/general-app.js.gz       : Core General UI logic
  - apps/common/tabs/general.html.gz       : Core General tab fragment
  - apps/common/js/preview-app.js.gz       : Core Preview tab UI/recording logic
  - apps/common/tabs/preview.html.gz       : Core Preview tab fragment
  - apps/weather/js/style-app.js.gz        : Weather Style tab UI logic
  - apps/weather/tabs/style.html.gz        : Weather Style tab fragment
  - apps/weather/js/data-app.js.gz         : Weather Data tab UI logic
  - apps/weather/tabs/data.html.gz         : Weather Data tab fragment
  - apps/finance/js/finance-app.js.gz      : finance web UI logic
  - apps/finance/tabs/finance.html.gz      : Finance tab fragment

The install script uploads them to the matching LittleFS paths on the device.
"""
from __future__ import annotations

import gzip
import re
import shutil
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))

from font_convert import to_vlw
from gen_assets import EMBEDDED_FONTS, ICON_CODES, ICON_SIZE, load_embedded_font, rle_icon

WEB_SRC = ROOT / "assets" / "web"
OUT = ROOT / "dist" / "offload"
WEB_FILES = [
    ("index.html", "apps/common/index.html"),
    ("css/app.css", "apps/common/css/app.css"),
    ("js/overlay.js", "apps/common/js/overlay.js"),
    ("js/vlw-viewer.js", "apps/common/js/vlw-viewer.js"),
    ("js/help.js", "apps/common/js/help.js"),
    ("js/app.js", "apps/common/js/app.js"),
    ("tabs/device.html", "apps/common/tabs/device.html"),
    ("js/icon-viewer.js", "apps/weather/js/icon-viewer.js"),
    ("js/general-app.js", "apps/common/js/general-app.js"),
    ("tabs/general.html", "apps/common/tabs/general.html"),
    ("js/preview-app.js", "apps/common/js/preview-app.js"),
    ("tabs/preview.html", "apps/common/tabs/preview.html"),
    ("js/style-app.js", "apps/weather/js/style-app.js"),
    ("tabs/style.html", "apps/weather/tabs/style.html"),
    ("js/data-app.js", "apps/weather/js/data-app.js"),
    ("tabs/data.html", "apps/weather/tabs/data.html"),
    ("js/finance-app.js", "apps/finance/js/finance-app.js"),
    ("tabs/finance.html", "apps/finance/tabs/finance.html"),
    ("tabs/finstyle.html", "apps/finance/tabs/style.html"),
]
OLD_OUTPUT_DIRS = ["icons", "fonts", "css", "js", "tabs"]
OLD_OUTPUT_FILES = ["index.html", "index.html.gz", "index.html.gt"]
ICON_MAGIC = b"AIC1"
ICON_BUF_MAX = 4352


def resolved_build_version() -> str:
    version_js = ROOT / "simulator" / "version.js"
    if version_js.exists():
        m = re.search(r'SIM_FW_VERSION\s*=\s*"([^"]*)"', version_js.read_text(encoding="utf-8"))
        if m:
            return m.group(1)
    header = ROOT / "src" / "assets" / "build_version.h"
    if header.exists():
        m = re.search(r'ALT_FW_VERSION\s+"([^"]*)"', header.read_text(encoding="utf-8"))
        if m:
            return m.group(1)
    return "dev"


def build_icon_pack() -> bytes:
    payloads = []
    for code in ICON_CODES:
        runs = rle_icon(ROOT / "assets" / "stock" / "icons" / f"n{code}d.png", ICON_SIZE)
        raw = bytearray()
        for n, v in runs:
            packed = (n << 20) | v
            raw.extend((packed & 0xFF, (packed >> 8) & 0xFF, (packed >> 16) & 0xFF))
        if not len(raw) or len(raw) > ICON_BUF_MAX or len(raw) % 3:
            raise SystemExit(f"icon {code}: invalid RLE size {len(raw)}")
        payloads.append(bytes(raw))
    header_len = 8 + len(payloads) * 8
    out = bytearray(struct.pack("<4sB3x", ICON_MAGIC, len(payloads)))
    off = header_len
    for raw in payloads:
        out.extend(struct.pack("<HHBB2x", off, len(raw), ICON_SIZE, ICON_SIZE))
        off += len(raw)
    for raw in payloads:
        out.extend(raw)
    return bytes(out)


def main():
    for rel in OLD_OUTPUT_DIRS:
        shutil.rmtree(OUT / rel, ignore_errors=True)
    shutil.rmtree(OUT / "apps" / "weather" / "fonts", ignore_errors=True)
    for rel in ["apps/weather/js/weather-app.js.gz", "apps/weather/tabs/weather.html.gz",
                "apps/weather/tabs/time.html.gz", "apps/common/js/apps-app.js.gz",
                "apps/common/tabs/apps.html.gz"]:
        old = OUT / rel
        if old.exists():
            old.unlink()
    for rel in OLD_OUTPUT_FILES:
        old_dst = OUT / rel
        if old_dst.exists():
            old_dst.unlink()
    icon_dir = OUT / "apps" / "weather" / "icons"
    font_dir = OUT / "apps" / "common" / "fonts"
    icon_dir.mkdir(parents=True, exist_ok=True)
    font_dir.mkdir(parents=True, exist_ok=True)
    icons = build_icon_pack()
    (icon_dir / "alt_icons.bin").write_bytes(icons)
    print(f"apps/weather/icons/alt_icons.bin: {len(icons)} bytes")
    for cfg in EMBEDDED_FONTS:
        data = to_vlw(load_embedded_font(cfg), cfg["name"])
        (font_dir / f'{cfg["name"]}.vlw').write_bytes(data)
        print(f'apps/common/fonts/{cfg["name"]}.vlw: {len(data)} bytes')
    build_ver = resolved_build_version()
    for rel, dest in WEB_FILES:
        src = WEB_SRC / rel
        dst = OUT / (dest + ".gz")
        dst.parent.mkdir(parents=True, exist_ok=True)
        payload = src.read_bytes()
        if rel == "index.html":
            payload = payload.replace(b"__BUILD_VERSION__", build_ver.encode("utf-8"))
        data = gzip.compress(payload, compresslevel=9, mtime=0)
        dst.write_bytes(data)
        print(f"{dest}.gz: {len(data)} bytes")


if __name__ == "__main__":
    main()
