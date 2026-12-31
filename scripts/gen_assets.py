#!/usr/bin/env python3
"""Generate firmware assets (fonts + weather icons) from the stock GeekMagic files.

Inputs live in assets/stock/:
  - icons/nXXd.png : transparent PNG weather icon set (codes
                     01,02,03,04,09,10,11,13,50)
  - fonts/boot.vlw : stock UI font used only to bake the embedded
                     boot/status font subset (no runtime LittleFS use)
  - fonts/Automate*.woff2, fonts/Automata*.otf : embedded UI fonts

Outputs:
  - src/assets/icons.h : RGB565+alpha run-length encoded icons
  - src/assets/fonts.h : embedded fallback message font subset (runtime UI
                         digits/letters load stock .vlw files from LittleFS)
  - src/assets/embedded_fonts.h : LZSS-compressed 4-bit-alpha UI fonts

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
# 24-bit RLE run: count(4) | alpha(4) | rgb565(16)
ICON_ALPHA_BITS = 4
ICON_MAX_RUN = 15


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

def _pack_icon_pixel(r: int, g: int, b: int, a: int) -> int:
    if a == 0:
        return 0
    max_a = (1 << ICON_ALPHA_BITS) - 1
    aq = (a * max_a + 127) // 255
    if aq == 0:
        return 0
    if a < 255:
        r = min(255, (r * 255 + a // 2) // a)
        g = min(255, (g * 255 + a // 2) // a)
        b = min(255, (b * 255 + a // 2) // a)
    color = ((r * 31 + 127) // 255) << 11
    color |= ((g * 63 + 127) // 255) << 5
    color |= (b * 31 + 127) // 255
    return (aq << 16) | color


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
            row.append(_pack_icon_pixel(r, g, b, a))
        out.append(row)
    return out


def rle_icon(path: Path, size: int):
    pixels = [v for row in load_icon(path, size) for v in row]
    runs = []  # [count, packed alpha+rgb565], continuous across rows
    for v in pixels:
        if runs and runs[-1][0] < ICON_MAX_RUN and runs[-1][1] == v:
            runs[-1][0] += 1
        else:
            runs.append([1, v])
    return runs


def emit_icon_array(var: str, runs) -> str:
    flats = []
    for n, v in runs:
        packed = (n << 20) | v
        flats.extend((packed & 0xFF, (packed >> 8) & 0xFF, (packed >> 16) & 0xFF))
    body = []
    for i in range(0, len(flats), 12):
        body.append("  " + ", ".join(f"0x{b:02x}" for b in flats[i : i + 12]) + ",")
    return f"static const uint8_t {var}[] PROGMEM = {{\n" + "\n".join(body) + "\n};\n"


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
        "struct IconRle { uint16_t w, h; const uint8_t* runs; uint16_t nruns; };",
        "",
    ]
    total_bytes = 0
    rows = []
    for code in ICON_CODES:
        var = f"icon_{code}"
        runs = rle_icon(STOCK / "icons" / f"n{code}d.png", ICON_SIZE)
        parts.append(emit_icon_array(var, runs))
        rows.append((var, ICON_SIZE, len(runs)))
        total_bytes += len(runs) * 3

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


EMBEDDED_CAP = 43
AUTOMATE_COLON_PAD_CROP = 0.5
UI_CHARS = sorted(
    set("0123456789:-°" + "NOW" + "".join(("SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT")))
)
AUTOMATE_FONTS = [
    {"var": "automate_regular", "name": "AutomateRegular",
     "file": "AutomateRegularW00.woff2", "crop_colon": AUTOMATE_COLON_PAD_CROP},
    {"var": "automate_light", "name": "AutomateLight",
     "file": "AutomateLightW00.woff2", "crop_colon": AUTOMATE_COLON_PAD_CROP},
]
AUTOMATA_FONTS = [
    {"var": "automata_regular", "name": "AutomataRegular",
     "file": "AutomataTRIALCopyrightEnricoSogari-Regular-BF67906caaa40e3.otf",
     "allow_missing": True,
     "synth_colon": {"dot_d": 5.5, "top_c": 28.0, "bottom_c": 9.0, "adv": 22}},
    {"var": "automata_light", "name": "AutomataLight",
     "file": "AutomataTRIALCopyrightEnricoSogari-Light-BF67906caa82e87.otf",
     "allow_missing": True,
     "synth_colon": {"dot_d": 5.0, "top_c": 28.0, "bottom_c": 9.0, "adv": 22}},
]
AUTOMATA_COLON_WIDTH_CROP = 0.4
DIGITAL7_FONTS = [
    {"var": "digital7_mono", "name": "Digital7Mono", "file": "digital-7 (mono).ttf",
     "allow_missing": True, "colon_width_scale": 0.3},
]
EMBEDDED_FONTS = AUTOMATE_FONTS + AUTOMATA_FONTS + DIGITAL7_FONTS


def load_embedded_font(cfg: dict):
    from font_convert import (convert_font, crop_glyph_padding_x, make_synthetic_colon,
                              quantize_glyph_alpha4)

    font = convert_font(STOCK / "fonts" / cfg["file"], EMBEDDED_CAP, UI_CHARS,
                        allow_missing=cfg.get("allow_missing", False))
    crop = cfg.get("crop_colon", 0)
    if crop > 0:
        for g in font["glyphs"]:
            if g["u"] == ord(":"):
                crop_glyph_padding_x(g, crop)
    if cfg.get("synth_colon") and not any(g["u"] == ord(":") for g in font["glyphs"]):
        colon = make_synthetic_colon(EMBEDDED_CAP, **cfg["synth_colon"])
        if AUTOMATA_COLON_WIDTH_CROP > 0:
            colon["adv"] = max(colon["gw"], round(colon["adv"] * (1.0 - AUTOMATA_COLON_WIDTH_CROP)))
            colon["dx"] = max(0, (colon["adv"] - colon["gw"]) // 2)
        colon["u"] = ord(":")
        font["glyphs"].append(colon)
        font["glyphs"].sort(key=lambda g: g["u"])
    colon_scale = cfg.get("colon_width_scale", 0)
    if colon_scale > 0:
        for g in font["glyphs"]:
            if g["u"] == ord(":"):
                g["adv"] = max(g["gw"], round(g["adv"] * colon_scale))
                g["dx"] = max(0, (g["adv"] - g["gw"]) // 2)
    for g in font["glyphs"]:
        quantize_glyph_alpha4(g)
    return font


def _encode_glyph_lzss_a4(bitmap: bytes) -> bytes:
    from font_convert import lzss_compress

    nibbles = [min(15, max(0, v // 17)) for v in bitmap]
    if len(nibbles) & 1:
        nibbles.append(0)
    packed = bytes(((nibbles[i + 1] << 4) | nibbles[i]) for i in range(0, len(nibbles), 2))
    return lzss_compress(packed)


def gen_embedded_fonts():
    OUT.mkdir(parents=True, exist_ok=True)
    parts = [
        "// Generated by scripts/gen_assets.py from Automate/Automata vector fonts.",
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
    for cfg in EMBEDDED_FONTS:
        var, name = cfg["var"], cfg["name"]
        font = load_embedded_font(cfg)
        comp = bytearray()
        recs = []
        for g in font["glyphs"]:
            c = _encode_glyph_lzss_a4(g["bitmap"])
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
    (OUT / "embedded_fonts.h").write_text("\n".join(parts))


def main():
    gen_icons()
    gen_fonts()
    gen_embedded_fonts()


if __name__ == "__main__":
    main()
