#!/usr/bin/env python3
"""Generate firmware assets (fonts + weather icons) from the stock GeekMagic files.

Inputs live in assets/stock/:
  - icons/nXXd.png : transparent PNG weather icon set (codes
                     01,02,03,04,09,10,11,13,50)
  - fonts/boot.vlw : stock UI font used only to bake the embedded
                     boot/status font subset (no runtime LittleFS use)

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
ICON_SIZE = 64  # shared by current and forecast icons (scaled at runtime)
ALPHA_THRESHOLD = 128  # source alpha below this is treated as transparent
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
    im = Image.open(path).convert("RGBA")
    # Premultiply alpha before resizing so transparent pixels don't darken edges.
    px = im.load()
    w, h = im.size
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a != 255:
                px[x, y] = (r * a // 255, g * a // 255, b * a // 255, a)
    im = im.resize((size, size), Image.LANCZOS)
    px = im.load()
    out = []
    for y in range(size):
        row = []
        for x in range(size):
            r, g, b, a = px[x, y]
            if a < ALPHA_THRESHOLD:
                row.append(None)  # transparent
            else:
                if a < 255:
                    r = min(255, (r * 255 + a // 2) // a)
                    g = min(255, (g * 255 + a // 2) // a)
                    b = min(255, (b * 255 + a // 2) // a)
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
    rows = []
    for code in ICON_CODES:
        var = f"icon_{code}"
        runs = rle_icon(STOCK / "icons" / f"n{code}d.png", ICON_SIZE)
        parts.append(emit_icon_array(var, runs))
        rows.append((var, ICON_SIZE, len(runs)))
        total_bytes += len(runs) * 4

    out = ["static const IconRle ICONS_WEATHER[WICON_COUNT] PROGMEM = {"]
    for var, size, nruns in rows:
        out.append(f"  {{{size}, {size}, {var}, {nruns}}},")
    out.append("};")
    parts.append("\n".join(out))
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
    boot_src = read_vlw(STOCK / "fonts" / "boot.vlw")
    small_chars = set(range(0x20, 0x7F)) | {0xB0}  # printable ASCII + degree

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
    parts.append(emit_font("small", boot_src, 13, small_chars))
    (OUT / "fonts.h").write_text("\n".join(parts))
    print("fonts.h written")


AUTOMATE_CAP = 43
AUTOMATE_COLON_SCALE = 0.5
AUTOMATE_CHARS = sorted(
    set("0123456789:-°" + "NOW" + "".join(("SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT")))
)
AUTOMATE_FONTS = [
    ("automate_regular", "AutomateRegular", "AutomateRegularW00.woff2"),
    ("automate_light", "AutomateLight", "AutomateLightW00.woff2"),
]


def load_automate_font(filename: str):
    from font_convert import convert_font, scale_glyph_x

    font = convert_font(STOCK / "fonts" / filename, AUTOMATE_CAP, AUTOMATE_CHARS)
    if AUTOMATE_COLON_SCALE != 1.0:
        for g in font["glyphs"]:
            if g["u"] == ord(":"):
                scale_glyph_x(g, AUTOMATE_COLON_SCALE)
    return font


def gen_automate_fonts():
    from font_convert import packbits_encode

    OUT.mkdir(parents=True, exist_ok=True)
    parts = [
        "// Generated by scripts/gen_assets.py from Automate WOFF2 fonts.",
        "#pragma once",
        "#include <Arduino.h>",
        "#include <pgmspace.h>",
        "",
        "struct EmbeddedGlyph {",
        "  uint16_t u;",
        "  int16_t dy;",
        "  uint8_t gh, gw;",
        "  uint8_t adv;",
        "  int8_t dx;",
        "  uint16_t off;",
        "  uint16_t len;",
        "};",
        "",
        "struct EmbeddedFont {",
        "  uint8_t count;",
        "  uint8_t cap;",
        "  const EmbeddedGlyph* glyphs;",
        "  const uint8_t* bitmap;",
        "};",
        "",
    ]
    for var, name, filename in AUTOMATE_FONTS:
        font = load_automate_font(filename)
        comp = bytearray()
        recs = []
        for g in font["glyphs"]:
            c = packbits_encode(g["bitmap"])
            if len(comp) + len(c) > 0xFFFF:
                raise SystemExit(f"{name}: compressed bitmap exceeds uint16 offset range")
            recs.append((g["u"], g["dy"], g["gh"], g["gw"], g["adv"], g["dx"], len(comp), len(c)))
            comp += c
        parts.append(f"// {name}: cap={font['cap']}px, {len(recs)} glyphs, {len(comp)} bytes compressed")
        parts.append(f"static const EmbeddedGlyph {var}_glyphs[{len(recs)}] PROGMEM = {{")
        for r in recs:
            parts.append("  {" + ", ".join(str(v) for v in r) + "},")
        parts.append("};")
        parts.append(f"static const uint8_t {var}_bitmap[{max(1, len(comp))}] PROGMEM = {{")
        data = bytes(comp) if comp else b"\x00"
        for i in range(0, len(data), 16):
            parts.append("  " + ", ".join(f"0x{b:02x}" for b in data[i : i + 16]) + ",")
        parts.append("};")
        parts.append(
            f"static const EmbeddedFont {var}_font PROGMEM = "
            f"{{{len(recs)}, {font['cap']}, {var}_glyphs, {var}_bitmap}};"
        )
        parts.append("")
        print(f"{name}: cap={font['cap']}px, {len(recs)} glyphs, {len(comp)} bytes compressed")
    (OUT / "automate_fonts.h").write_text("\n".join(parts))


def main():
    gen_icons()
    gen_fonts()
    gen_automate_fonts()


if __name__ == "__main__":
    main()
