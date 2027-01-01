/* AIC1 icon pack viewer (alt_icons.bin). */
(function (global) {
  'use strict';

  function parse(buffer) {
    if (buffer.byteLength < 8) throw new Error('File too small for AIC1 header');
    const b = new Uint8Array(buffer);
    if (b[0] !== 0x41 || b[1] !== 0x49 || b[2] !== 0x43 || b[3] !== 0x31) {
      throw new Error('Not an AIC1 icon pack');
    }
    const dv = new DataView(buffer);
    const count = b[4];
    const base = 8;
    if (base + count * 8 > buffer.byteLength) throw new Error('Truncated icon table');
    const entries = [];
    for (let i = 0; i < count; i++) {
      const o = base + i * 8;
      const off = dv.getUint16(o, true);
      const len = dv.getUint16(o + 2, true);
      const w = dv.getUint8(o + 4);
      const h = dv.getUint8(o + 5);
      if (!len || len % 3 || off + len > buffer.byteLength || !w || !h) {
        throw new Error('Invalid icon entry ' + i);
      }
      entries.push({ off, len, w, h, nruns: len / 3 });
    }
    return { count, entries };
  }

  function decodeIcon(buffer, entry) {
    const b = new Uint8Array(buffer);
    const native = document.createElement('canvas');
    native.width = entry.w;
    native.height = entry.h;
    const cx = native.getContext('2d');
    const im = cx.createImageData(entry.w, entry.h);
    const d = im.data;
    const total = entry.w * entry.h;
    let px = 0;
    let p = entry.off;
    const end = entry.off + entry.len;
    while (p + 3 <= end && px < total) {
      const v = b[p] | (b[p + 1] << 8) | (b[p + 2] << 16);
      p += 3;
      const count = (v >>> 20) & 15;
      const a4 = (v >>> 16) & 15;
      const c = v & 0xFFFF;
      const r = Math.round(((c >>> 11) & 31) * 255 / 31);
      const g = Math.round(((c >>> 5) & 63) * 255 / 63);
      const bl = Math.round((c & 31) * 255 / 31);
      const a = a4 * 17;
      for (let i = 0; i < count && px < total; i++, px++) {
        d[px * 4] = r;
        d[px * 4 + 1] = g;
        d[px * 4 + 2] = bl;
        d[px * 4 + 3] = a;
      }
    }
    cx.putImageData(im, 0, 0);
    return native;
  }

  function render(buffer, container) {
    const pack = parse(buffer);
    container.textContent = '';
    const meta = document.createElement('div');
    meta.className = 'vlwmeta';
    meta.textContent = 'AIC1 icon pack · ' + pack.count + ' icons · ' + buffer.byteLength + ' bytes';
    container.appendChild(meta);
    if (!pack.entries.length) return;
    const grid = document.createElement('div');
    grid.className = 'icon-grid';
    pack.entries.forEach((entry, i) => {
      const card = document.createElement('div');
      card.className = 'icon-card';
      const native = decodeIcon(buffer, entry);
      const shown = document.createElement('canvas');
      const scale = 2;
      shown.width = entry.w * scale;
      shown.height = entry.h * scale;
      const sc = shown.getContext('2d');
      sc.imageSmoothingEnabled = false;
      sc.drawImage(native, 0, 0, shown.width, shown.height);
      const label = document.createElement('div');
      label.className = 'icon-label';
      label.textContent = '#' + i + ' · ' + entry.w + '×' + entry.h + ' · ' + entry.nruns + ' runs';
      card.append(shown, label);
      grid.appendChild(card);
    });
    container.appendChild(grid);
  }

  global.IconViewer = { parse, render };
})(window);
