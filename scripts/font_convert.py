#!/usr/bin/env python3
"""Convert vector fonts to VLW bytes / embedded glyph data for the firmware."""
from __future__ import annotations

import io
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageFont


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


def convert_font(path, cap: int, chars):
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
            raise SystemExit(f"glyph {ch!r} missing in {path}")
        g["u"] = ord(ch)
        glyphs.append(g)
    digit = next(g for g in glyphs if g["u"] == ord("0"))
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


def packbits_encode(data: bytes) -> bytes:
    out = bytearray()
    n = len(data)
    i = 0
    while i < n:
        run = 1
        while i + run < n and data[i + run] == data[i] and run < 128:
            run += 1
        if run >= 3:
            out.append(257 - run)
            out.append(data[i])
            i += run
            continue
        start = i
        i += 1
        while i < n and i - start < 128:
            if i + 2 < n and data[i] == data[i + 1] == data[i + 2]:
                break
            i += 1
        out.append(i - start - 1)
        out += data[start:i]
    return bytes(out)


def packbits_decode(data: bytes) -> bytes:
    out = bytearray()
    i = 0
    n = len(data)
    while i < n:
        c = data[i]
        i += 1
        if c < 128:
            count = c + 1
            out += data[i : i + count]
            i += count
        elif c != 128:
            count = 257 - c
            out += bytes([data[i]]) * count
            i += 1
    return bytes(out)
