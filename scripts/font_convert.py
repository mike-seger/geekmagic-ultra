#!/usr/bin/env python3
"""Convert vector fonts to VLW bytes / embedded glyph data for the firmware."""
from __future__ import annotations

import io
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


def _load_font_loader(path: Path):
    """Return a factory for FreeType fonts at a given pixel size."""
    path = Path(path)
    raw = path.read_bytes()
    try:
        ImageFont.truetype(io.BytesIO(raw), 16)
        data = raw
    except OSError:
        if path.suffix.lower() != ".woff2" or not shutil.which("woff2_decompress"):
            raise
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / path.name
            src.write_bytes(raw)
            subprocess.run(["woff2_decompress", str(src)], check=True)
            data = src.with_suffix(".ttf").read_bytes()
    return lambda px: ImageFont.truetype(io.BytesIO(data), px)


def _render_glyph(font, ch: str):
    mask, off = font.getmask2(ch, mode="L", anchor="ls")
    w, h = mask.size
    if w == 0 or h == 0:
        return None
    im = Image.frombytes("L", (w, h), bytes(mask))
    bb = im.getbbox()
    if not bb:
        return None
    x0, y0, x1, y1 = bb
    glyph = im.crop(bb)
    return {
        "gw": x1 - x0,
        "gh": y1 - y0,
        "adv": max(1, round(font.getlength(ch))),
        "dx": off[0] + x0,
        "dy": -(off[1] + y0),
        "bitmap": glyph.tobytes(),
    }


def _pixel_size_for_cap(loader, cap: int) -> int:
    h200 = _render_glyph(loader(200), "0")["gh"]
    guess = max(1, round(cap * 200 / h200))
    best = None
    for px in range(max(1, guess - 6), guess + 7):
        h = _render_glyph(loader(px), "0")["gh"]
        if best is None or abs(h - cap) < best[0]:
            best = (abs(h - cap), px, h)
    if best[0] != 0:
        raise SystemExit(f"no pixel size gives digit height {cap}px (closest {best[2]} at {best[1]}px)")
    return best[1]


def convert_font(path, cap: int, chars, allow_missing: bool = False):
    """Rasterize chars so digit '0' is cap pixels tall; return glyph records."""
    loader = _load_font_loader(Path(path))
    px = _pixel_size_for_cap(loader, cap)
    font = loader(px)
    notdef = _render_glyph(font, "\ue123")
    glyphs = []
    for ch in chars:
        g = _render_glyph(font, ch)
        if g is None or (
            notdef is not None
            and g["gw"] == notdef["gw"]
            and g["gh"] == notdef["gh"]
            and g["bitmap"] == notdef["bitmap"]
        ):
            if allow_missing:
                continue
            raise SystemExit(f"glyph {ch!r} missing in {path}")
        g["u"] = ord(ch)
        glyphs.append(g)
    digit = next((g for g in glyphs if g["u"] == ord("0")), None)
    if digit is None:
        raise SystemExit(f"missing digit '0' in {path}")
    if digit["gh"] != cap:
        raise SystemExit(f"digit height {digit['gh']} != {cap} in {path}")
    for g in glyphs:
        if not (0 <= g["gw"] <= 255 and 0 <= g["gh"] <= 255 and 0 <= g["adv"] <= 255):
            raise SystemExit(f"glyph {chr(g['u'])!r} too large for embedded format in {path}")
        if not (-128 <= g["dx"] <= 127):
            raise SystemExit(f"glyph {chr(g['u'])!r} dx out of range in {path}")
    return {"cap": cap, "px": px, "glyphs": glyphs}


def crop_glyph_padding_x(g: dict, fraction: float) -> None:
    """Crop a fraction of a glyph's horizontal side padding, keeping the bitmap."""
    gw, adv, dx = g["gw"], g["adv"], g["dx"]
    left = max(0, dx)
    right = max(0, adv - dx - gw)
    pad = left + right
    if pad <= 0 or fraction <= 0:
        return
    remain = max(0, round(pad * (1.0 - fraction)))
    new_left = round(remain * left / pad)
    new_right = remain - new_left
    g["dx"] = new_left
    g["adv"] = gw + new_left + new_right


def quantize_glyph_alpha4(g: dict) -> None:
    """Quantize a glyph bitmap to 4-bit alpha expanded back to 0..255."""
    g["bitmap"] = bytes((((v * 15 + 127) // 255) * 17) for v in g["bitmap"])


def make_synthetic_colon(cap: int, dot_d: float = 5.5, top_c: float = 28.0,
                         bottom_c: float = 9.0, adv: int = 22, ss: int = 16) -> dict:
    """Build a two-round-dot colon sized relative to the cap height."""
    max_y = top_c + dot_d / 2
    w = max(1, round(dot_d * ss))
    h = max(1, round(max_y * ss))
    im = Image.new("L", (w, h), 0)
    draw = ImageDraw.Draw(im)
    r = dot_d * ss / 2
    for cy in (top_c, bottom_c):
        y = (max_y - cy) * ss
        draw.ellipse((w / 2 - r, y - r, w / 2 + r, y + r), fill=255)
    im = im.resize((max(1, round(w / ss)), max(1, round(h / ss))), Image.LANCZOS)
    im = im.point(lambda v: ((v * 15 + 127) // 255) * 17)
    bb = im.getbbox()
    if not bb:
        raise SystemExit("synthetic colon rendered empty")
    im = im.crop(bb)
    gw, gh = im.size
    top_above = top_c + dot_d / 2
    pad_top = round(2 * ((cap - top_above) - (cap - gh) / 2))
    if pad_top < 0:
        pad_top = 0
    out = Image.new("L", (gw, gh + pad_top), 0)
    out.paste(im, (0, pad_top))
    return {
        "gw": gw,
        "gh": gh + pad_top,
        "adv": max(adv, gw),
        "dx": max(0, (adv - gw) // 2),
        "dy": round(top_above) + pad_top,
        "bitmap": out.tobytes(),
    }


def lzss_compress(data: bytes, window: int = 2048, maxlen: int = 18) -> bytes:
    """Compress to flag-byte LZSS tokens: 1=literal, 0=15-bit backreference."""
    out = bytearray()
    n = len(data)
    i = 0
    flags = 0
    fcount = 0
    flagpos = 0

    def start_token(is_literal: bool) -> None:
        nonlocal flags, fcount, flagpos
        if fcount == 0:
            flagpos = len(out)
            out.append(0)
        if is_literal:
            flags |= 1 << fcount
        fcount += 1
        if fcount == 8:
            out[flagpos] = flags
            flags = 0
            fcount = 0

    while i < n:
        best_len = 0
        best_off = 0
        start = max(0, i - window)
        for j in range(start, i):
            if data[j] != data[i]:
                continue
            l = 1
            while l < maxlen and i + l < n and data[j + l] == data[i + l]:
                l += 1
            if l > best_len:
                best_len = l
                best_off = i - j
                if l == maxlen:
                    break
        if best_len >= 3:
            start_token(False)
            val = ((best_len - 3) << 11) | (best_off - 1)
            out.append(val & 0xFF)
            out.append((val >> 8) & 0xFF)
            i += best_len
        else:
            start_token(True)
            out.append(data[i])
            i += 1
    if fcount:
        out[flagpos] = flags
    return bytes(out)


def lzss_decompress(data: bytes, out_len: int) -> bytes:
    out = bytearray()
    i = 0
    while i < len(data) and len(out) < out_len:
        flags = data[i]
        i += 1
        for bit in range(8):
            if i >= len(data) or len(out) >= out_len:
                break
            if flags & (1 << bit):
                out.append(data[i])
                i += 1
            else:
                val = data[i] | (data[i + 1] << 8)
                i += 2
                length = (val >> 11) + 3
                dist = (val & 0x7FF) + 1
                for _ in range(length):
                    out.append(out[-dist])
    if len(out) != out_len:
        raise ValueError(f"LZSS decode size {len(out)} != {out_len}")
    return bytes(out)


def to_vlw(font: dict, name: str) -> bytes:
    """Serialize converted glyphs in the TFT_eSPI VLW v11 layout."""
    glyphs = font["glyphs"]
    cap = font["cap"]
    out = bytearray(struct.pack(">6I", len(glyphs), 11, cap, 0, cap, 0))
    for g in glyphs:
        out += struct.pack(">7i", g["u"], g["gh"], g["gw"], g["adv"], g["dy"], g["dx"], 0)
    for g in glyphs:
        out += g["bitmap"]
    out += bytes([len(name)]) + name.encode() + bytes([len("Regular")]) + b"Regular" + bytes([1])
    return bytes(out)
