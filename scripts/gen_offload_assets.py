#!/usr/bin/env python3
"""Generate the LittleFS asset files used by the firmware (icons + custom VLW fonts).

Outputs to dist/offload/:
  - icons/alt_icons.bin : weather icon RLE table (magic AIC1)
  - fonts/<Font>.vlw    : Automate/Automata/Digital7Mono VLW fonts

The install script uploads them to /icons and /fonts on the device.
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))

from font_convert import to_vlw
from gen_assets import EMBEDDED_FONTS, ICON_CODES, ICON_SIZE, load_embedded_font, rle_icon

OUT = ROOT / "dist" / "offload"
ICON_MAGIC = b"AIC1"
ICON_BUF_MAX = 4352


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
    icon_dir = OUT / "icons"
    font_dir = OUT / "fonts"
    icon_dir.mkdir(parents=True, exist_ok=True)
    font_dir.mkdir(parents=True, exist_ok=True)
    icons = build_icon_pack()
    (icon_dir / "alt_icons.bin").write_bytes(icons)
    print(f"icons/alt_icons.bin: {len(icons)} bytes")
    for cfg in EMBEDDED_FONTS:
        data = to_vlw(load_embedded_font(cfg), cfg["name"])
        (font_dir / f'{cfg["name"]}.vlw').write_bytes(data)
        print(f'fonts/{cfg["name"]}.vlw: {len(data)} bytes')


if __name__ == "__main__":
    main()
