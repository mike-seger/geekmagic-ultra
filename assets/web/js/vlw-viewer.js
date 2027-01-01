/* Minimal VLW v11 viewer: parses glyph table and renders an alpha glyph grid. */
(function (global) {
  'use strict';

  function parse(buffer) {
    const dv = new DataView(buffer);
    if (buffer.byteLength < 24) throw new Error('File too small for VLW header');
    const count = dv.getUint32(0, false);
    const version = dv.getUint32(4, false);
    const yadv = dv.getUint32(8, false);
    const ascent = dv.getUint32(16, false);
    const descent = dv.getUint32(20, false);
    if (count > 4096) throw new Error('Invalid glyph count');
    const bmBase = 24 + count * 28;
    if (bmBase > buffer.byteLength) throw new Error('Truncated glyph table');
    const glyphs = [];
    const bytes = new Uint8Array(buffer);
    let off = bmBase;
    for (let i = 0; i < count; i++) {
      const o = 24 + i * 28;
      const u = dv.getUint32(o, false);
      const gh = dv.getInt32(o + 4, false);
      const gw = dv.getInt32(o + 8, false);
      const adv = dv.getInt32(o + 12, false);
      const dy = dv.getInt32(o + 16, false);
      const dx = dv.getInt32(o + 20, false);
      if (gh < 0 || gw < 0 || gw > 512 || gh > 512) throw new Error('Invalid glyph dimensions');
      const len = gw * gh;
      if (off + len > buffer.byteLength) throw new Error('Truncated glyph bitmap data');
      glyphs.push({ u, gh, gw, adv, dy, dx, off });
      off += len;
    }
    return { count, version, yadv, ascent, descent, glyphs, buffer, bytes };
  }

  function glyphCanvas(g, bytes) {
    const c = document.createElement('canvas');
    c.width = Math.max(1, g.gw);
    c.height = Math.max(1, g.gh);
    if (!g.gw || !g.gh) return c;
    const cx = c.getContext('2d');
    const im = cx.createImageData(g.gw, g.gh);
    const d = im.data;
    const n = g.gw * g.gh;
    for (let i = 0; i < n; i++) {
      const a = bytes[g.off + i];
      d[i * 4] = 255;
      d[i * 4 + 1] = 255;
      d[i * 4 + 2] = 255;
      d[i * 4 + 3] = a;
    }
    cx.putImageData(im, 0, 0);
    return c;
  }

  function render(buffer, container) {
    const font = parse(buffer);
    container.textContent = '';
    const meta = document.createElement('div');
    meta.className = 'vlwmeta';
    meta.textContent =
      'VLW v' + font.version + ' · ' + font.glyphs.length + ' glyphs · ascent ' +
      font.ascent + ' · descent ' + font.descent + ' · yadvance ' + font.yadv;
    container.appendChild(meta);
    if (!font.glyphs.length) return;

    let maxGw = 1, maxGh = Math.max(1, font.ascent || 1);
    for (const g of font.glyphs) {
      if (g.gw > maxGw) maxGw = g.gw;
      if (g.gh > maxGh) maxGh = g.gh;
    }
    const scale = Math.min(1, 72 / maxGh);
    const cellW = Math.max(48, Math.ceil(maxGw * scale) + 14);
    const cellH = Math.ceil(maxGh * scale) + 28;
    const width = 720;
    const cols = Math.max(1, Math.floor(width / cellW));
    const rows = Math.ceil(font.glyphs.length / cols);
    const canvas = document.createElement('canvas');
    canvas.className = 'vlwcanvas';
    canvas.width = width;
    canvas.height = Math.min(2000, rows * cellH + 8);
    const ctx = canvas.getContext('2d');
    ctx.fillStyle = '#0b0e12';
    ctx.fillRect(0, 0, canvas.width, canvas.height);
    ctx.font = '10px system-ui, sans-serif';
    ctx.textBaseline = 'top';

    font.glyphs.forEach((g, idx) => {
      const col = idx % cols;
      const row = Math.floor(idx / cols);
      const x = col * cellW + 7;
      const y = row * cellH + 7;
      if (g.gw && g.gh) {
        ctx.drawImage(glyphCanvas(g, font.bytes), x, y,
          Math.max(1, g.gw * scale), Math.max(1, g.gh * scale));
      }
      ctx.fillStyle = '#93a2b3';
      const label = g.u >= 32 && g.u < 127
        ? (String.fromCharCode(g.u) === ' ' ? 'SPACE' : String.fromCharCode(g.u))
        : 'U+' + g.u.toString(16).toUpperCase().padStart(4, '0');
      ctx.fillText(label, x, row * cellH + Math.ceil(maxGh * scale) + 10);
    });
    container.appendChild(canvas);
  }

  global.VlwViewer = { parse, render };
})(window);
