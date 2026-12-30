#!/usr/bin/env python3
"""Generate firmware assets (fonts + weather icons) from the stock GeekMagic files.

Inputs live in assets/stock/:
  - icons/nXXd.jpg : the 86x86 weather icon set from the stock Ultra-V9.0.55 filesystem
                     (codes 01,02,03,04,09,10,11,13,50; V9.0.55 ships day icons only)
  - fonts/*.vlw    : stock TFT_eSPI smooth fonts (AF120 digits, Alibaba20 UI text)

Outputs:
  - src/assets/icons.h : RGB565 run-length encoded icons
  - src/assets/fonts.h : embedded fallback message font subset (runtime UI
                         digits/letters load stock .vlw files from LittleFS)

Usage: python3 scripts/gen_assets.py
"""
from __future__ import annotations

import math
import struct
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
STOCK = ROOT / "assets" / "stock"
OUT = ROOT / "src" / "assets"

ICON_CODES = ["01", "02", "03", "04", "09", "10", "11", "13", "50"]
CURRENT_ICON_SIZE = 56
FORECAST_ICON_SIZE = 64
BG_THRESHOLD = 40  # max(r,g,b) below this is treated as transparent
QUANT_BITS = 4     # per-channel posterisation; keeps RLE small, visually clean


# --------------------------------------------------------------------------- vlw

def read_vlw(path: Path):
    d = path.read_bytes()
    gcount, version, yadvance, _, ascent, descent = struct.unpack_from(">6I", d, 0)
    glyphs = []
    bitmap_off = 24 + 28 * gcount
    off = 0
    for i in range(gcount):
        u, gh, gw, adv, dy, dx, pad = struct.unpack_from(">7i", d, 24 + i * 28)
        bm = d[bitmap_off + off : bitmap_off + off + gw * gh]
        off += gw * gh
        im = Image.frombytes("L", (gw, gh), bm) if gw and gh else None
        glyphs.append(dict(u=u, gh=gh, gw=gw, adv=adv, dy=dy, dx=dx, im=im))
    return dict(gcount=gcount, version=version, size=yadvance,
                ascent=ascent, descent=descent, glyphs=glyphs)


def scale_vlw(font: dict, target_cap: int, charset: set[int], name: str) -> bytes:
    """Scale a vlw font so digit height equals target_cap and keep only charset."""
    ref = next(g for g in font["glyphs"] if g["u"] == ord("0"))
    scale = target_cap / ref["gh"]

    kept = [g for g in font["glyphs"] if g["u"] in charset]
    kept.sort(key=lambda g: g["u"])

    cap = round(ref["gh"] * scale)
    metrics = []
    bitmaps = []
    for g in kept:
        gw = max(1, round(g["gw"] * scale)) if g["gw"] else 0
        gh = max(1, round(g["gh"] * scale)) if g["gh"] else 0
        adv = max(1, round(g["adv"] * scale))
        dy = round(g["dy"] * scale)
        dx = round(g["dx"] * scale)
        if gw and gh and g["im"] is not None:
            im = g["im"].resize((gw, gh), Image.LANCZOS)
            bm = im.tobytes()
        else:
            bm = b""
        metrics.append((g["u"], gh, gw, adv, dy, dx, 0))
        bitmaps.append(bm)

    out = bytearray()
    out += struct.pack(">6I", len(kept), 11, cap, 0, cap, 0)
    for m in metrics:
        out += struct.pack(">7i", *m)
    for bm in bitmaps:
        out += bm
    # TFT_eSPI trailer (not needed for in-memory fonts, kept for format validity)
    out += bytes([len(name)]) + name.encode() + bytes([len("Regular")]) + b"Regular" + bytes([1])
    return bytes(out)


def c_array(data: bytes) -> str:
    lines = []
    for i in range(0, len(data), 16):
        chunk = data[i : i + 16]
        lines.append("  " + ", ".join(f"0x{b:02x}" for b in chunk) + ",")
    return "\n".join(lines)


# ------------------------------------------------------------------------- icons

def load_icon(path: Path, size: int):
    im = Image.open(path).convert("RGB").resize((size, size), Image.LANCZOS)
    px = im.load()
    out = []
    for y in range(size):
        row = []
        for x in range(size):
            r, g, b = px[x, y]
            if max(r, g, b) < BG_THRESHOLD:
                row.append(None)  # transparent
            else:
                sh = 8 - QUANT_BITS
                r = (r >> sh) << sh
                g = (g >> sh) << sh
                b = (b >> sh) << sh
                row.append(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
        out.append(row)
    return out


def rle_icon(path: Path, size: int):
    pixels = load_icon(path, size)
    runs = []  # (count, color565) per row; color 0 == transparent
    for y in range(size):
        x = 0
        while x < size:
            c = pixels[y][x]
            n = 1
            while x + n < size and pixels[y][x + n] == c:
                n += 1
            runs.append((n, 0 if c is None else c))
            x += n
    return runs


def emit_icon_array(var: str, runs) -> str:
    flats = []
    for n, c in runs:
        flats.append(n)
        flats.append(c)
    body = []
    for i in range(0, len(flats), 12):
        body.append("  " + ", ".join(str(v) for v in flats[i : i + 12]) + ",")
    return f"static const uint16_t {var}[] PROGMEM = {{\n" + "\n".join(body) + "\n};\n"


def gen_icons():
    OUT.mkdir(parents=True, exist_ok=True)
    parts = [
        "// Generated by scripts/gen_assets.py from stock GeekMagic weather icons.",
        "#pragma once",
        "#include <Arduino.h>",
        "#include <pgmspace.h>",
        "",
        "enum WeatherIconId {",
        "  WICON_01 = 0, WICON_02, WICON_03, WICON_04, WICON_09,",
        "  WICON_10, WICON_11, WICON_13, WICON_50, WICON_COUNT",
        "};",
        "",
        "struct IconRle { uint16_t w, h; const uint16_t* runs; uint16_t nruns; };",
        "",
    ]
    total_bytes = 0
    tables = {"current": [], "forecast": []}

    for idx, code in enumerate(ICON_CODES):
        var = f"icon_cur_{code}"
        runs = rle_icon(STOCK / "icons" / f"n{code}d.jpg", CURRENT_ICON_SIZE)
        parts.append(emit_icon_array(var, runs))
        tables["current"].append((var, CURRENT_ICON_SIZE, len(runs)))
        total_bytes += len(runs) * 4
    for idx, code in enumerate(ICON_CODES):
        var = f"icon_fc_{code}"
        runs = rle_icon(STOCK / "icons" / f"n{code}d.jpg", FORECAST_ICON_SIZE)
        parts.append(emit_icon_array(var, runs))
        tables["forecast"].append((var, FORECAST_ICON_SIZE, len(runs)))
        total_bytes += len(runs) * 4

    def table(name, rows):
        out = [f"static const IconRle {name}[WICON_COUNT] PROGMEM = {{"]
        for var, size, nruns in rows:
            out.append(f"  {{{size}, {size}, {var}, {nruns}}},")
        out.append("};")
        return "\n".join(out)

    parts.append(table("ICONS_CURRENT", tables["current"]))
    parts.append("")
    parts.append(table("ICONS_FORECAST", tables["forecast"]))
    parts.append("")
    (OUT / "icons.h").write_text("\n".join(parts))
    print(f"icons.h: {total_bytes} bytes of RLE data")


# ------------------------------------------------------------------------- fonts

def emit_font(name: str, font: dict, target_cap: int, charset: set[int],
              fallback: dict | None = None, normalize_digits: bool = False) -> str:
    """Scale a vlw font so digit height == target_cap, keep charset, emit C arrays."""
    ref = next(g for g in font["glyphs"] if g["u"] == ord("0"))
    scale = target_cap / ref["gh"]
    by_u = {g["u"]: g for g in font["glyphs"]}

    fb_by_u = {}
    fb_scale = 0.0
    if fallback is not None:
        fb_ref = next(g for g in fallback["glyphs"] if g["u"] == ord("0"))
        fb_scale = target_cap / fb_ref["gh"]
        fb_by_u = {g["u"]: g for g in fallback["glyphs"]}

    kept = []
    for u in sorted(charset):
        if u in by_u:
            kept.append((by_u[u], scale))
        elif u in fb_by_u:
            kept.append((fb_by_u[u], fb_scale))
    cap = round(ref["gh"] * scale)

    glyph_lines = []
    bitmap = bytearray()
    for g, gscale in kept:
        if g["u"] == ord(" "):
            glyph_lines.append((0, g["u"], 0, 0, 0, 0, 0))
            continue
        gw = max(1, round(g["gw"] * gscale)) if g["gw"] else 0
        gh = max(1, round(g["gh"] * gscale)) if g["gh"] else 0
        adv = max(1, round(g["adv"] * gscale))
        dy = round(g["dy"] * gscale)
        dx = round(g["dx"] * gscale)
        if normalize_digits:
            if ord("0") <= g["u"] <= ord("9"):
                # Keep every digit at full cap height and on the same baseline so
                # narrow/flat digits like 1/4/7 do not sit visibly higher.
                gh = cap
                dy = cap
            elif g["u"] in (ord(":"), ord("-")):
                # Centre punctuation on the digit cap height.
                gh = max(1, gh)
                top = (cap - gh) // 2
                dy = cap - top
        off = len(bitmap)
        if gw and gh and g["im"] is not None:
            im = g["im"].resize((gw, gh), Image.LANCZOS)
            bitmap += im.tobytes()
        glyph_lines.append((off, g["u"], gh, gw, adv, dy, dx))

    out = [f"// {name}: cap={cap}px, {len(kept)} glyphs, {len(bitmap)} bytes of bitmaps"]
    out.append(f"static const uint8_t font_{name}_bitmap[{max(1, len(bitmap))}] PROGMEM = {{")
    data = bytes(bitmap) if bitmap else b"\x00"
    for i in range(0, len(data), 16):
        out.append("  " + ", ".join(f"0x{b:02x}" for b in data[i : i + 16]) + ",")
    out.append("};")
    out.append(f"static const AltGlyph font_{name}_glyphs[{len(glyph_lines)}] PROGMEM = {{")
    for off, u, gh, gw, adv, dy, dx in glyph_lines:
        # struct order: off, u, dy, h, w, adv, dx
        out.append(f"  {{{off}, {u}, {dy}, {gh}, {gw}, {adv}, {dx}}},")
    out.append("};")
    out.append(
        f'static const AltFont font_{name} PROGMEM = {{{len(glyph_lines)}, {cap}, 5, '
        f"font_{name}_glyphs, font_{name}_bitmap}};"
    )
    out.append("")
    return "\n".join(out)


def gen_fonts():
    OUT.mkdir(parents=True, exist_ok=True)
    ali = read_vlw(STOCK / "fonts" / "Alibaba20.vlw")
    small_chars = set(ord(c) for c in "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ +-:./°")

    parts = [
        "// Generated by scripts/gen_assets.py from stock GeekMagic fonts.",
        "#pragma once",
        "#include <Arduino.h>",
        "#include <pgmspace.h>",
        "",
        "struct AltGlyph {",
        "  uint32_t off;",
        "  uint16_t u;",
        "  int16_t dy;",
        "  uint8_t h, w, adv;",
        "  int8_t dx;",
        "};",
        "",
        "struct AltFont {",
        "  uint16_t count;",
        "  uint8_t ascent;",
        "  uint8_t space_adv;",
        "  const AltGlyph* glyphs;",
        "  const uint8_t* bitmap;",
        "};",
        "",
    ]
    parts.append(emit_font("small", ali, 13, small_chars))
    (OUT / "fonts.h").write_text("\n".join(parts))
    print("fonts.h written")


def main():
    gen_icons()
    gen_fonts()


if __name__ == "__main__":
    main()
