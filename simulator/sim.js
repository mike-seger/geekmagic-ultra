/* SmallTV Ultra HTML simulator — renders the firmware UI on a 240x240 canvas. */
(() => {
  'use strict';

  const FW_VERSION = (typeof SIM_FW_VERSION !== 'undefined' && SIM_FW_VERSION) ? SIM_FW_VERSION : 'dev';

  const W = 240, H = 240;
  const canvas = document.getElementById('screen');
  const ctx = canvas.getContext('2d');
  const img = ctx.createImageData(W, H);
  const fb = new Uint16Array(W * H);

  const WD = ['SUN', 'MON', 'TUE', 'WED', 'THU', 'FRI', 'SAT'];
  const FONT_ORDER = SIM_ASSETS.fontOrder;
  const FONT_IDS = SIM_ASSETS.fontIds || FONT_ORDER.map((_, i) => i);
  const FONT_BY_ID = Object.fromEntries(FONT_IDS.map((id, i) => [id, FONT_ORDER[i]]));
  const FONT_ID = Object.fromEntries(FONT_ORDER.map((n, i) => [n, FONT_IDS[i]]));
  const REF0 = {
    Alibaba20: 14, apps: 21,
    AutomateRegular: 43, AutomateLight: 43, AutomataRegular: 43, AutomataLight: 43,
    Digital7Mono: 43,
  };

  const STYLE_DEFS = [
    { key: 'clock', label: 'Clock', min: 20, max: 58, accent: true },
    { key: 'seconds', label: 'Seconds', min: 10, max: 58 },
    { key: 'date', label: 'Date', min: 8, max: 20 },
    { key: 'date_day', label: 'Date Weekday', min: 8, max: 20 },
    { key: 'day', label: 'Weekday', min: 8, max: 20 },
    { key: 'high', label: 'High', min: 8, max: 16 },
    { key: 'low', label: 'Low', min: 8, max: 16 },
    { key: 'curtemp', label: 'Current', min: 8, max: 16 },
  ];
  const THEMES = SIM_ASSETS.themes || [];
  const STYLE_DEFAULT = THEMES.length
    ? JSON.parse(JSON.stringify(THEMES[0].style))
    : {
      clock:   { "f": 5, "s": 52, "w": 0, "c": 63488 },
      seconds: { "f": 5, "s": 42, "w": 0, "c": 59423 },
      date:    { "f": 6, "s": 15, "w": 0, "c": 65504 },
      date_day: { "f": 6, "s": 15, "w": 0, "c": 65504 },
      day:     { "f": 6, "s": 15, "w": 0, "c": 65504 },
      high:    { "f": 5, "s": 16, "w": 0, "c": 62759 },
      low:     { "f": 5, "s": 16, "w": 0, "c": 36575 },
      curtemp: { "f": 5, "s": 15, "w": 0, "c": 65535 },
      accent: 2016,
      border: 4878,
      bg: 0,
      cur_icon: 48,
      fc_icon: 50,
      bottom_margin: 2
    };
  const EL_MIN = Object.fromEntries(STYLE_DEFS.map(d => [d.key, d.min]));
  const EL_MAX = Object.fromEntries(STYLE_DEFS.map(d => [d.key, d.max]));

  const LS_STYLE = 'smalltv-alt-style-v1';
  const LS_THEME = 'smalltv-alt-theme-v1';
  const LS_SETTINGS = 'smalltv-alt-sim-v1';
  const LS_FINANCE = 'smalltv-alt-sim-finance-v1';
  const LS_APPS = 'smalltv-alt-sim-apps-v1';

  const FIN_COLOR_DEFS = [
    ['bg', 'Background'], ['quotes_bg', 'Quotes background'], ['chart_bg', 'Chart background'], ['border', 'Card border'],
    ['badge', 'Badge'], ['badge_text', 'Badge text'], ['symbol', 'Symbol'], ['clock', 'Clock'],
    ['price', 'Price'], ['up', 'Positive change & chart'], ['down', 'Negative change & chart'],
    ['muted', 'Loading / muted'], ['grid', 'Chart grid'], ['range', 'Trend range label'],
  ];
  const FIN_COLOR_DEFAULT = {
    bg: 99, quotes_bg: 2246, chart_bg: 2246, border: 6538, badge: 15390, badge_text: 63455,
    symbol: 63455, clock: 63455, price: 63455, up: 16114, down: 64203,
    muted: 38232, grid: 6505, range: 63455, badge_auto: true,
  };
  const FIN_SAMPLE_PRICES = { BTC: 48382, ETH: 1587, SOL: 60.48, AAPL: 337.33, NVDA: 134.85, MSFT: 457.31 };
  const FIN_ALIASES = {
    APPLE: 'AAPL', NVIDIA: 'NVDA', MICROSOFT: 'MSFT', TESLA: 'TSLA',
    AMAZON: 'AMZN', ALPHABET: 'GOOGL', GOOGLE: 'GOOGL', META: 'META',
  };
  const FIN_CRYPTO_QUOTES = ['USDT', 'USDC', 'BUSD', 'FDUSD', 'TUSD', 'EUR', 'TRY', 'USD', 'GBP', 'AUD', 'JPY', 'BRL', 'BTC', 'ETH', 'BNB'];
  const FIN_CRYPTO_BASES = ['BTC', 'ETH', 'SOL', 'BNB', 'XRP', 'DOGE', 'ADA', 'AVAX', 'LINK', 'DOT', 'LTC', 'BCH', 'XLM', 'TRX', 'SHIB', 'UNI', 'ATOM', 'MATIC', 'NEAR', 'ICP', 'APT', 'ARB', 'OP', 'TON', 'SUI', 'FIL', 'ETC', 'AAVE', 'ALGO', 'VET', 'SAND', 'MANA'];

  const state = {
    style: clone(STYLE_DEFAULT),
    theme: THEMES.length ? THEMES[0].name : '',
    settings: {
      ssid: 'planetfuse', pass: '', city: 'Zürich', lat: 47.3769, lon: 8.5417,
      unit: 0, refresh: 20, brt: 80, nen: 0, nstart: 22, nend: 7, nb2: 10,
      tzm: 0, tzo: 1,
    },
    weather: null,
    weatherSource: 'sample',
    finance: {
      symbols: ['BTC', 'ETH', 'SOL', 'AAPL', 'NVDA', 'MSFT'],
      cycle_s: 8, refresh_min: 10, row_gap: 4, stay: -1, current: 0,
      colors: Object.assign({}, FIN_COLOR_DEFAULT),
      quotes: {}, source: 'sample',
      nextCycle: Date.now() + 8000, lastRefresh: Date.now(),
    },
    apps: { mode: 0, app: 0, cycle_s: 30, nextSwitch: Date.now() + 30000 },
    wifi: { ap: false, connected: true, ip: '192.168.10.13', apSsid: 'SmallTV-ALT-123456' },
    apForced: false,
    screenMode: 'normal',
    messageLines: ['', '', ''],
    recovery: false,
    bootCount: 0,
    lastBootMs: Date.now(),
  };

  function clone(o) { return JSON.parse(JSON.stringify(o)); }

  function styleJsonText(st) {
    const keys = ['clock', 'seconds', 'date', 'date_day', 'day', 'high', 'low', 'curtemp'];
    const quoted = keys.map(k => JSON.stringify(k));
    const maxLen = Math.max(...quoted.map(k => k.length));
    const lines = ['{'];
    keys.forEach((k, idx) => {
      const qk = quoted[idx];
      const e = st[k] || STYLE_DEFAULT[k];
      const pad = ' '.repeat(maxLen - qk.length + 1);
      lines.push(`  ${qk}:${pad}{ "f": ${e.f}, "s": ${e.s}, "w": ${e.w}, "c": ${e.c} },`);
    });
    lines.push(`  "accent": ${st.accent},`);
    lines.push(`  "border": ${st.border},`);
    lines.push(`  "bg": ${st.bg},`);
    lines.push(`  "cur_icon": ${st.cur_icon},`);
    lines.push(`  "fc_icon": ${st.fc_icon},`);
    lines.push(`  "bottom_margin": ${st.bottom_margin ?? 2}`);
    lines.push('}');
    return lines.join('\n');
  }
  let toastTimer = null;
  function toast(msg, ms = 5000) {
    if (msg === undefined || msg === null || msg === '') return;
    let el = document.getElementById('toast');
    if (!el) {
      el = document.createElement('div');
      el.id = 'toast';
      el.setAttribute('role', 'status');
      el.setAttribute('aria-live', 'polite');
      document.body.appendChild(el);
    }
    el.textContent = String(msg);
    el.classList.remove('show');
    void el.offsetWidth;
    el.classList.add('show');
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => el.classList.remove('show'), ms);
  }

  function $(id) { return document.getElementById(id); }
  function clamp(v, a, b) { return v < a ? a : v > b ? b : v; }

  function normalizeStyle(st) {
    for (const d of STYLE_DEFS) {
      const e = st[d.key] || (st[d.key] = clone(STYLE_DEFAULT[d.key]));
      const fid = parseInt(e.f, 10) || 0;
      e.f = FONT_BY_ID[fid] ? fid : FONT_ID.Alibaba20;
      e.s = clamp(parseInt(e.s, 10) || 13, d.min, d.max);
      e.w = e.w ? 1 : 0;
      e.c = clamp(parseInt(e.c, 10) || 0, 0, 0xFFFF);
    }
    st.accent = clamp(parseInt(st.accent, 10) || 0, 0, 0xFFFF);
    st.border = clamp(parseInt(st.border, 10) || 0, 0, 0xFFFF);
    st.bg = clamp(parseInt(st.bg, 10) || 0, 0, 0xFFFF);
    st.cur_icon = clamp(parseInt(st.cur_icon, 10) || 42, 20, 48);
    st.fc_icon = clamp(parseInt(st.fc_icon, 10) || 64, 24, 72);
    const bm = parseInt(st.bottom_margin, 10);
    st.bottom_margin = Number.isFinite(bm) ? clamp(bm, 0, 20) : 2;
    return st;
  }

  function c565hex(c) {
    const r = Math.round(((c >> 11) & 31) * 255 / 31);
    const g = Math.round(((c >> 5) & 63) * 255 / 63);
    const b = Math.round((c & 31) * 255 / 31);
    return '#' + [r, g, b].map(v => v.toString(16).padStart(2, '0')).join('');
  }
  function hex565(hex) {
    const n = parseInt(hex.slice(1), 16);
    return (((n >> 16) & 0xF8) << 8) | (((n >> 8) & 0xFC) << 3) | ((n & 0xFF) >> 3);
  }

  // ---------------------------------------------------------------- drawing

  function fillScreen(c) { fb.fill(c); }
  function setPixel(x, y, c) {
    if (x >= 0 && x < W && y >= 0 && y < H) fb[y * W + x] = c;
  }
  function fillRect(x, y, w, h, c) {
    x = Math.trunc(x); y = Math.trunc(y); w = Math.trunc(w); h = Math.trunc(h);
    let x0 = Math.max(0, x), y0 = Math.max(0, y);
    let x1 = Math.min(W, x + w), y1 = Math.min(H, y + h);
    for (let yy = y0; yy < y1; yy++) {
      const row = yy * W;
      for (let xx = x0; xx < x1; xx++) fb[row + xx] = c;
    }
  }
  function drawFastHLine(x, y, w, c) { fillRect(x, y, w, 1, c); }
  function drawFastVLine(x, y, h, c) { fillRect(x, y, 1, h, c); }
  function drawCircleHelper(x0, y0, rr, cornername, c) {
    if (rr <= 0) return;
    let f = 1 - rr, ddF_x = 1, ddF_y = -2 * rr, xe = 0, xs = 0, len = 0;
    do {
      while (f < 0) { ++xe; f += (ddF_x += 2); }
      f += (ddF_y += 2);
      if (xe - xs === 1) {
        if (cornername & 1) { setPixel(x0 - xe, y0 - rr, c); setPixel(x0 - rr, y0 - xe, c); }
        if (cornername & 2) { setPixel(x0 + rr, y0 - xe, c); setPixel(x0 + xs + 1, y0 - rr, c); }
        if (cornername & 4) { setPixel(x0 + xs + 1, y0 + rr, c); setPixel(x0 + rr, y0 + xs + 1, c); }
        if (cornername & 8) { setPixel(x0 - rr, y0 + xs + 1, c); setPixel(x0 - xe, y0 + rr, c); }
      } else {
        len = xe - xs++;
        if (cornername & 1) { drawFastHLine(x0 - xe, y0 - rr, len, c); drawFastVLine(x0 - rr, y0 - xe, len, c); }
        if (cornername & 2) { drawFastVLine(x0 + rr, y0 - xe, len, c); drawFastHLine(x0 + xs, y0 - rr, len, c); }
        if (cornername & 4) { drawFastHLine(x0 + xs, y0 + rr, len, c); drawFastVLine(x0 + rr, y0 + xs, len, c); }
        if (cornername & 8) { drawFastVLine(x0 - rr, y0 + xs, len, c); drawFastHLine(x0 - xe, y0 + rr, len, c); }
      }
      xs = xe;
    } while (xe < rr--);
  }
  function drawRoundRect(x, y, w, h, r, c) {
    drawFastHLine(x + r, y, w - r - r, c);
    drawFastHLine(x + r, y + h - 1, w - r - r, c);
    drawFastVLine(x, y + r, h - r - r, c);
    drawFastVLine(x + w - 1, y + r, h - r - r, c);
    drawCircleHelper(x + r, y + r, r, 1, c);
    drawCircleHelper(x + w - r - 1, y + r, r, 2, c);
    drawCircleHelper(x + w - r - 1, y + h - r - 1, r, 4, c);
    drawCircleHelper(x + r, y + h - r - 1, r, 8, c);
  }

  function fillCircle(x0, y0, r, c) {
    for (let dy = -r; dy <= r; dy++) {
      const dx = Math.floor(Math.sqrt(Math.max(0, r * r - dy * dy)));
      drawFastHLine(x0 - dx, y0 + dy, dx * 2 + 1, c);
    }
  }
  function fillRoundRect(x, y, w, h, r, c) {
    fillRect(x + r, y, w - r - r, h, c);
    fillRect(x, y + r, w, h - r - r, c);
    fillCircle(x + r, y + r, r, c);
    fillCircle(x + w - r - 1, y + r, r, c);
    fillCircle(x + w - r - 1, y + h - r - 1, r, c);
    fillCircle(x + r, y + h - r - 1, r, c);
  }
  function drawLine(x0, y0, x1, y1, c) {
    let dx = Math.abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    let dy = -Math.abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    let err = dx + dy;
    for (;;) {
      setPixel(x0, y0, c);
      if (x0 === x1 && y0 === y1) break;
      const e2 = 2 * err;
      if (e2 >= dy) { err += dy; x0 += sx; }
      if (e2 <= dx) { err += dx; y0 += sy; }
    }
  }
  function rgb565(r, g, b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }

  function blend565(fg, bg, a) {
    let rxb = bg & 0xF81F;
    const df = ((fg & 0xF81F) - rxb) >>> 0;
    rxb = (rxb + ((Math.imul(df, a >> 2) >>> 0) >>> 6)) >>> 0;
    let xgx = bg & 0x07E0;
    const dg = ((fg & 0x07E0) - xgx) >>> 0;
    xgx = (xgx + ((Math.imul(dg, a) >>> 0) >>> 8)) >>> 0;
    return (rxb & 0xF81F) | (xgx & 0x07E0);
  }

  // ---------------------------------------------------------------- assets

  const fontCache = new Map();
  const iconCache = [];

  function b64Bytes(b64) {
    const bin = atob(b64);
    const out = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
    return out;
  }

  function getFont(fontId) {
    const name = FONT_BY_ID[fontId] || FONT_ORDER[0];
    if (fontCache.has(name)) return fontCache.get(name);
    const bytes = b64Bytes(SIM_ASSETS.fonts[name]);
    const dv = new DataView(bytes.buffer);
    const gcount = dv.getUint32(0);
    const glyphs = new Map();
    let off = 24 + gcount * 28;
    for (let i = 0; i < gcount; i++) {
      const o = 24 + i * 28;
      const u = dv.getUint32(o);
      const gh = dv.getInt32(o + 4);
      const gw = dv.getInt32(o + 8);
      const adv = dv.getInt32(o + 12);
      const dy = dv.getInt32(o + 16);
      const dx = dv.getInt32(o + 20);
      glyphs.set(u, { bmOff: off, gh, gw, adv, dy, dx });
      off += gw * gh;
    }
    const f = { name, bytes, glyphs };
    fontCache.set(name, f);
    return f;
  }

  function getIcon(idx) {
    const raw = SIM_ASSETS.weather[idx] || SIM_ASSETS.weather[0];
    if (!iconCache[idx]) {
      const bytes = b64Bytes(raw.runs);
      const pixels = new Uint32Array(raw.w * raw.h);
      let px = 0;
      for (let o = 0; o + 3 <= bytes.byteLength && px < pixels.length; o += 3) {
        const v = bytes[o] | (bytes[o + 1] << 8) | (bytes[o + 2] << 16);
        const count = (v >>> 20) & 0x0F;
        const alpha = ((v >>> 16) & 0x0F) * 17;
        const color = v & 0xFFFF;
        const val = (alpha << 16) | color;
        for (let k = 0; k < count && px < pixels.length; k++) pixels[px++] = val;
      }
      iconCache[idx] = { w: raw.w, h: raw.h, pixels };
    }
    return iconCache[idx];
  }

  function mix565(c00, c10, c01, c11, wx, wy) {
    const r0 = ((c00 >> 11) & 0x1F) * (256 - wx) + ((c10 >> 11) & 0x1F) * wx;
    const r1 = ((c01 >> 11) & 0x1F) * (256 - wx) + ((c11 >> 11) & 0x1F) * wx;
    const g0 = ((c00 >> 5) & 0x3F) * (256 - wx) + ((c10 >> 5) & 0x3F) * wx;
    const g1 = ((c01 >> 5) & 0x3F) * (256 - wx) + ((c11 >> 5) & 0x3F) * wx;
    const b0 = (c00 & 0x1F) * (256 - wx) + (c10 & 0x1F) * wx;
    const b1 = (c01 & 0x1F) * (256 - wx) + (c11 & 0x1F) * wx;
    const r = (r0 * (256 - wy) + r1 * wy) >> 16;
    const g = (g0 * (256 - wy) + g1 * wy) >> 16;
    const b = (b0 * (256 - wy) + b1 * wy) >> 16;
    return (r << 11) | (g << 5) | b;
  }

  function drawIcon(idx, x, y, size, bg) {
    const ic = getIcon(idx);
    size = clamp(Math.round(size), 1, 128);
    const comp = new Uint16Array(ic.w * ic.h);
    for (let i = 0; i < comp.length; i++) {
      const v = ic.pixels[i];
      const a = v >>> 16;
      const c = v & 0xFFFF;
      comp[i] = a ? blend565(c, bg, a) : bg;
    }
    const maxfx = (ic.w - 1) * 256;
    const maxfy = (ic.h - 1) * 256;
    for (let ty = 0; ty < size; ty++) {
      let fy = Math.floor(((2 * ty + 1) * ic.h * 128) / size) - 128;
      if (fy < 0) fy = 0;
      if (fy > maxfy) fy = maxfy;
      const y0 = fy >> 8;
      const y1 = Math.min(y0 + 1, ic.h - 1);
      const wy = fy & 255;
      for (let tx = 0; tx < size; tx++) {
        let fx = Math.floor(((2 * tx + 1) * ic.w * 128) / size) - 128;
        if (fx < 0) fx = 0;
        if (fx > maxfx) fx = maxfx;
        const x0 = fx >> 8;
        const x1 = Math.min(x0 + 1, ic.w - 1);
        const wx = fx & 255;
        setPixel(x + tx, y + ty, mix565(
          comp[y0 * ic.w + x0], comp[y0 * ic.w + x1],
          comp[y1 * ic.w + x0], comp[y1 * ic.w + x1], wx, wy));
      }
    }
  }

  function spaceAdv(size) { return Math.max(2, Math.floor((size * 2) / 5)); }

  function renderStyled(draw, fontId, size, weight, x, yTop, str, color, bg) {
    if (!str || !str.length || size <= 0) return 0;
    const primary = getFont(fontId);
    const fallback = fontId === FONT_ID.Alibaba20 ? null : getFont(FONT_ID.Alibaba20);
    const rowPx = new Uint16Array(128);
    const rowA = bg === null ? new Uint8Array(128) : null;
    let cx = x;
    for (const ch of str) {
      const u = ch.codePointAt(0);
      if (u === 32) { cx += spaceAdv(size); continue; }
      let g = primary.glyphs.get(u);
      let fid = fontId;
      if (!g && fallback) { g = fallback.glyphs.get(u); fid = FONT_ID.Alibaba20; }
      if (!g) { cx += spaceAdv(size); continue; }
      const refh = REF0[FONT_BY_ID[fid] || FONT_ORDER[0]];
      const sfp = Math.floor((size * 256 + Math.floor(refh / 2)) / refh);
      const dw = Math.max(1, (g.gw * sfp + 128) >> 8);
      if (dw > 128) { cx += spaceAdv(size); continue; }
      let dh, top;
      const isDigit = u >= 48 && u <= 57;
      if (isDigit) {
        dh = size; top = yTop;
      } else if (u === 58 || u === 45) {
        dh = Math.max(1, (g.gh * sfp + 128) >> 8);
        top = yTop + Math.trunc((size - dh) / 2);
      } else {
        dh = Math.max(1, (g.gh * sfp + 128) >> 8);
        const dhs = (g.dy * sfp + 128) >> 8;
        top = yTop + size - dhs;
      }
      const gx = cx + Math.trunc((g.dx * sfp + 128) / 256);
      if (draw) {
        const font = fid === fontId ? primary : fallback;
        const src = font.bytes;
        const sw = g.gw, sh = g.gh;
        const maxfx = (sw - 1) * 256, maxfy = (sh - 1) * 256;
        const fxarr = new Int32Array(dw);
        for (let tx = 0; tx < dw; tx++) {
          let fx = Math.floor(((2 * tx + 1) * sw * 128) / dw) - 128;
          if (fx < 0) fx = 0;
          if (fx > maxfx) fx = maxfx;
          fxarr[tx] = fx;
        }
        for (let ty = 0; ty < dh; ty++) {
          let fy = Math.floor(((2 * ty + 1) * sh * 128) / dh) - 128;
          if (fy < 0) fy = 0;
          if (fy > maxfy) fy = maxfy;
          const y0 = fy >> 8;
          const y1 = Math.min(y0 + 1, sh - 1);
          const wy = fy & 255;
          for (let tx = 0; tx < dw; tx++) {
            const fx = fxarr[tx];
            let x0 = fx >> 8;
            if (x0 < 0) x0 = 0;
            if (x0 >= sw) x0 = sw - 1;
            const x1 = Math.min(x0 + 1, sw - 1);
            const wx = fx & 255;
            const base0 = g.bmOff + y0 * sw;
            const base1 = g.bmOff + y1 * sw;
            const a00 = src[base0 + x0], a10 = src[base0 + x1];
            const a01 = src[base1 + x0], a11 = src[base1 + x1];
            const topv = a00 * (256 - wx) + a10 * wx;
            const botv = a01 * (256 - wx) + a11 * wx;
            const a = (topv * (256 - wy) + botv * wy) >> 16;
            if (rowA) rowA[tx] = a;
            else rowPx[tx] = a ? blend565(color, bg, a) : bg;
          }
          const ry = top + ty;
          if (ry >= 0 && ry < H) {
            if (rowA) {
              for (let tx = 0; tx < dw; tx++) {
                const a = rowA[tx];
                if (!a) continue;
                const px = gx + tx;
                if (px >= 0 && px < W) fb[ry * W + px] = blend565(color, fb[ry * W + px], a);
                if (weight) {
                  const px2 = px + 1;
                  if (px2 >= 0 && px2 < W) fb[ry * W + px2] = blend565(color, fb[ry * W + px2], a);
                }
              }
            } else {
              for (let tx = 0; tx < dw; tx++) {
                const px = gx + tx;
                if (px >= 0 && px < W) fb[ry * W + px] = rowPx[tx];
              }
              if (weight) {
                for (let tx = 0; tx < dw; tx++) {
                  const px = gx + 1 + tx;
                  if (px >= 0 && px < W) fb[ry * W + px] = rowPx[tx];
                }
              }
            }
          }
        }
      }
      let adv = (g.adv * sfp + 128) >> 8;
      if (adv < 1) adv = 1;
      cx += adv;
    }
    let width = cx - x;
    if (weight) width++;
    return width;
  }

  function dateDashShift(fontId, size, weight, str, dashIndex) {
    if (fontId !== FONT_ID.Digital7Mono) return 0;
    const primary = getFont(fontId);
    const fallback = fontId === FONT_ID.Alibaba20 ? null : getFont(FONT_ID.Alibaba20);
    let dash = primary.glyphs.get(45);
    let dashFid = fontId;
    if (!dash && fallback) { dash = fallback.glyphs.get(45); dashFid = FONT_ID.Alibaba20; }
    const nextU = str.codePointAt(dashIndex + 1);
    let next = primary.glyphs.get(nextU);
    let nextFid = fontId;
    if (!next && fallback) { next = fallback.glyphs.get(nextU); nextFid = FONT_ID.Alibaba20; }
    if (!dash || !next) return 0;
    const dref = REF0[FONT_BY_ID[dashFid] || FONT_ORDER[0]];
    const nref = REF0[FONT_BY_ID[nextFid] || FONT_ORDER[0]];
    const dsfp = Math.floor((size * 256 + Math.floor(dref / 2)) / dref);
    const nsfp = Math.floor((size * 256 + Math.floor(nref / 2)) / nref);
    const adv = Math.max(1, (dash.adv * dsfp + 128) >> 8);
    const dashRight = Math.trunc(((dash.dx + dash.gw) * dsfp + 128) / 256);
    const nextLeft = Math.trunc((next.dx * nsfp + 128) / 256);
    const rightPad = Math.max(0, adv - dashRight) + (weight ? 1 : 0);
    const freeGap = adv + nextLeft - dashRight;
    const maxShift = Math.floor((adv * 7 + 5) / 10);
    const allow = Math.max(0, freeGap - rightPad);
    return Math.min(maxShift, allow);
  }

  function renderStyledDate(draw, fontId, size, weight, x, yTop, str, color, bg) {
    if (!str) return 0;
    const dashIndex = str.indexOf('-');
    if (fontId === FONT_ID.Digital7Mono && dashIndex >= 0 && dashIndex < str.length - 1) {
      const shift = dateDashShift(fontId, size, weight, str, dashIndex);
      if (shift > 0) {
        const pre = str.slice(0, dashIndex + 1);
        const suffix = str.slice(dashIndex + 1);
        const preAdv = renderStyled(false, fontId, size, 0, 0, 0, pre, 0, 0);
        const sufW = renderStyled(false, fontId, size, weight, 0, 0, suffix, 0, 0);
        if (preAdv < 0 || sufW < 0) return renderStyled(draw, fontId, size, weight, x, yTop, str, color, bg);
        if (draw) {
          renderStyled(true, fontId, size, weight, x + preAdv - shift, yTop, suffix, color, bg);
          renderStyled(true, fontId, size, weight, x, yTop, pre, color, bg);
        }
        return preAdv - shift + sufW;
      }
    }
    return renderStyled(draw, fontId, size, weight, x, yTop, str, color, bg);
  }

  // ---------------------------------------------------------------- UI render

  const OUTER_X = 4, OUTER_Y = 4, OUTER_W = 232, OUTER_H = 232;
  const GRID_MID_X = OUTER_X + OUTER_W / 2;
  const DATE_X = 8, DATE_Y = 8, TIME_X = 8, DATE_TIME_GAP = 7;
  const TOP_TEXT_RIGHT = OUTER_X + OUTER_W - 4;

  function dateGap(datePx) {
    return Math.max(3, Math.floor((datePx * 2) / 5));
  }

  function fitDateLine(daySt, dateSt, wd, ds) {
    const target = TOP_TEXT_RIGHT - DATE_X;
    const measure = (fontId, px, weight, text, date) =>
      date ? renderStyledDate(false, fontId, px, weight, 0, 0, text, 0, 0)
        : renderStyled(false, fontId, px, weight, 0, 0, text, 0, 0);
    const day0 = measure(daySt.f, daySt.s, daySt.w, wd, false);
    const date0 = measure(dateSt.f, dateSt.s, dateSt.w, ds, true);
    const fallback = () => ({
      dayPx: daySt.s,
      datePx: dateSt.s,
      gap: dateGap(dateSt.s),
    });
    if (!day0 || !date0) return fallback();
    const baseW = day0 + dateGap(dateSt.s) + date0;
    if (!baseW) return fallback();
    const scale = target / baseW;
    let curDay = Math.max(1, Math.round(daySt.s * scale));
    let curDate = Math.max(1, Math.round(dateSt.s * scale));
    let best = null;
    for (let iter = 0; iter < 5; iter++) {
      const dw = measure(daySt.f, curDay, daySt.w, wd, false);
      const tw = measure(dateSt.f, curDate, dateSt.w, ds, true);
      if (!dw || !tw) break;
      const gap = dateGap(curDate);
      const width = dw + gap + tw;
      if (width <= target && (!best || width > best.width)) {
        best = { dayPx: curDay, datePx: curDate, gap, width };
      }
      if (width === target) break;
      const ratio = target / width;
      let nextDay = Math.max(1, Math.round(curDay * ratio));
      let nextDate = Math.max(1, Math.round(curDate * ratio));
      if (nextDay === curDay && nextDate === curDate) {
        if (width > target) {
          if (curDay >= curDate) nextDay = Math.max(1, curDay - 1);
          else nextDate = Math.max(1, curDate - 1);
        } else {
          break;
        }
        if (nextDay === curDay && nextDate === curDate) break;
      }
      curDay = nextDay;
      curDate = nextDate;
    }
    return best || fallback();
  }

  function layoutFor(clockSize, bottomMargin, timeY) {
    const gridBottom = Math.max(24, 239 - bottomMargin);
    let topDivY = timeY + clockSize + 7;
    if (((gridBottom - (topDivY + 1) + 1) & 1) === 0) topDivY++;
    const gridY = topDivY + 1;
    const gridMidY = Math.floor((gridY + gridBottom) / 2);
    return {
      topDivY, gridY, gridMidY, gridBottom,
      cellLeft: [OUTER_X + 1, GRID_MID_X + 1],
      cellRight: [GRID_MID_X - 1, OUTER_X + OUTER_W - 2],
      cellTop: [gridY, gridMidY + 1],
      cellBottom: [gridMidY - 1, gridBottom],
    };
  }

  function localParts() {
    let off;
    if (state.settings.tzm) off = Math.round(state.settings.tzo * 60) * 60;
    else if (state.weather && state.weather.utcOffsetSec !== undefined) off = state.weather.utcOffsetSec;
    else off = -new Date().getTimezoneOffset() * 60;
    const d = new Date(Date.now() + off * 1000);
    return {
      year: d.getUTCFullYear(), month: d.getUTCMonth() + 1, day: d.getUTCDate(),
      hour: d.getUTCHours(), min: d.getUTCMinutes(), sec: d.getUTCSeconds(),
      wday: d.getUTCDay(), offsetSec: off,
    };
  }

  function formatTemp(celsius) {
    let v = Math.round(celsius);
    if (state.settings.unit) v = Math.round(celsius * 9 / 5 + 32);
    return v + '°';
  }

  function sampleWeather() {
    const now = new Date();
    const days = [];
    const highs = [3, 0, -2, -7], lows = [-2, -4, -7, -10], icons = [1, 2, 3, 0];
    for (let i = 0; i < 4; i++) {
      const d = new Date(now.getTime() + i * 86400000);
      days.push({ icon: icons[i], tmax: highs[i], tmin: lows[i], wday: d.getDay() });
    }
    return {
      valid: true, curIcon: 0, curTemp: -3,
      utcOffsetSec: -new Date().getTimezoneOffset() * 60,
      days,
    };
  }

  function wmoToIcon(code) {
    if (code === 0) return 0;
    if (code === 1) return 1;
    if (code === 2) return 2;
    if (code === 3) return 3;
    if (code === 45 || code === 48) return 8;
    if (code >= 51 && code <= 57) return 4;
    if (code === 61 || code === 63 || code === 65 || code === 66 || code === 67 || code === 82) return 5;
    if (code >= 71 && code <= 77) return 7;
    if (code === 80 || code === 81) return 4;
    if (code === 85 || code === 86) return 7;
    if (code >= 95) return 6;
    return 2;
  }

  function renderUI() {
    const st = state.style;
    const bg = st.bg;
    const t = localParts();
    const daySt = st.date_day || st.day, dateSt = st.date, clockSt = st.clock, secSt = st.seconds;
    const wd = WD[t.wday];
    const ds = `${String(t.year).padStart(4, '0')}-${String(t.month).padStart(2, '0')}-${String(t.day).padStart(2, '0')}`;
    const df = fitDateLine(daySt, dateSt, wd, ds);
    const maxh = Math.max(df.dayPx, df.datePx);
    const timeY = DATE_Y + maxh + DATE_TIME_GAP;
    const L = layoutFor(clockSt.s, st.bottom_margin ?? 2, timeY);
    fillScreen(bg);
    drawFastHLine(0, L.topDivY, W, st.border);
    drawFastVLine(GRID_MID_X, L.gridY, L.gridBottom - L.gridY + 1, st.border);
    drawFastHLine(0, L.gridMidY, W, st.border);

    const topDay = DATE_Y + (maxh - df.dayPx);
    const topDate = DATE_Y + (maxh - df.datePx);
    const dayW = renderStyled(false, daySt.f, df.dayPx, daySt.w, 0, 0, wd, 0, bg);
    const dateW = renderStyledDate(false, dateSt.f, df.datePx, dateSt.w, 0, 0, ds, 0, bg);
    const lineW = dayW + df.gap + dateW;
    const target = TOP_TEXT_RIGHT - DATE_X;
    const startX = DATE_X + Math.max(0, Math.floor((target - lineW) / 2));
    let x = startX + renderStyled(true, daySt.f, df.dayPx, daySt.w, startX, topDay, wd, dateSt.c, bg);
    renderStyledDate(true, dateSt.f, df.datePx, dateSt.w, x + df.gap, topDate, ds, dateSt.c, bg);

    const weather = state.weather;
    const labelFor = i => i === 0 ? 'NOW' : WD[weather.days[i].wday];
    const curTempStr = formatTemp(weather.curTemp ?? 0);

    let textColW = 0;
    for (let i = 0; i < 4; i++) {
      textColW = Math.max(
        textColW,
        renderStyled(false, st.day.f, st.day.s, st.day.w, 0, 0, labelFor(i), 0, bg),
        renderStyled(false, st.high.f, st.high.s, st.high.w, 0, 0, formatTemp(weather.days[i].tmax), 0, bg),
        renderStyled(false, st.low.f, st.low.s, st.low.w, 0, 0, formatTemp(weather.days[i].tmin), 0, bg),
      );
    }
    for (let i = 0; i < 4; i++) {
      const x0 = L.cellLeft[i & 1], x1 = L.cellRight[i & 1];
      const y0 = L.cellTop[i >> 1], y1 = L.cellBottom[i >> 1];
      const cellH = y1 - y0 + 1;
      const iconSize = Math.min(i === 0 ? st.cur_icon : st.fc_icon, cellH);
      const areaX0 = x0 + 4 + textColW + 4;
      let areaX1 = x1;
      let areaY0 = y0;
      let areaY1 = y1;
      if (i === 0) {
        // Largest free rectangle in the NOW cell: right of the left text column
        // and below the current temperature at the top-right, inset from border.
        areaX1 = x1 - 4;
        areaY0 = y0 + 6 + st.curtemp.s + 4;
        areaY1 = y1 - 4;
        if (areaY0 > areaY1) areaY0 = areaY1;
        if (areaX0 > areaX1) areaX1 = areaX0;
      }
      const areaW = areaX1 - areaX0 + 1;
      const areaH = areaY1 - areaY0 + 1;
      let iconX = Math.floor(areaX0 + (areaW - iconSize) / 2);
      if (iconX < x0 + 1) iconX = x0 + 1;
      if (iconX + iconSize - 1 > x1) iconX = x1 - iconSize + 1;
      let iconY = Math.floor(areaY0 + (areaH - iconSize) / 2);
      if (iconY < y0 + 1) iconY = y0 + 1;
      if (iconY + iconSize - 1 > y1) iconY = y1 - iconSize + 1;
      drawIcon(i === 0 ? (weather.curIcon || 0) : weather.days[i].icon, iconX, iconY, iconSize, bg);
    }
    for (let i = 0; i < 4; i++) {
      const x0 = L.cellLeft[i & 1], y0 = L.cellTop[i >> 1], y1 = L.cellBottom[i >> 1];
      renderStyled(true, st.day.f, st.day.s, st.day.w, x0 + 4, y0 + 4, labelFor(i), st.day.c, bg);
      const lowTop = y1 - st.low.s - 4;
      const highTop = lowTop - st.high.s - 7;
      renderStyled(true, st.high.f, st.high.s, st.high.w, x0 + 4, highTop, formatTemp(weather.days[i].tmax), st.high.c, bg);
      renderStyled(true, st.low.f, st.low.s, st.low.w, x0 + 4, lowTop, formatTemp(weather.days[i].tmin), st.low.c, bg);
    }
    {
      const ct = st.curtemp;
      const curTempW = renderStyled(false, ct.f, ct.s, ct.w, 0, 0, curTempStr, 0, bg);
      let ctx = L.cellRight[0] - 3 - curTempW;
      if (ctx < L.cellLeft[0] + 4) ctx = L.cellLeft[0] + 4;
      renderStyled(true, ct.f, ct.s, ct.w, ctx, L.cellTop[0] + 6, curTempStr, ct.c, bg);
    }

    const hh = String(t.hour).padStart(2, '0');
    const mm = String(t.min).padStart(2, '0');
    const ss = String(t.sec).padStart(2, '0');
    x = TIME_X + renderStyled(true, clockSt.f, clockSt.s, clockSt.w, TIME_X, timeY, hh, clockSt.c, bg);
    x += renderStyled(true, clockSt.f, clockSt.s, clockSt.w, x, timeY, ':', st.accent, bg);
    x += renderStyled(true, clockSt.f, clockSt.s, clockSt.w, x, timeY, mm, st.accent, bg);
    let secTop = timeY + clockSt.s - secSt.s;
    if (secTop < 0) secTop = 0;
    renderStyled(true, secSt.f, secSt.s, secSt.w, x + 3, secTop, ss, secSt.c, bg);
  }

  function canonicalSymbol(raw) {
    let sym = '';
    for (const ch of String(raw || '').toUpperCase()) {
      if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) sym += ch;
    }
    if (!sym) return '';
    return FIN_ALIASES[sym] || sym;
  }

  function parseFinSymbols(csv) {
    const out = [];
    for (const part of String(csv || '').split(/[\s,;]+/)) {
      const sym = canonicalSymbol(part);
      if (sym && !out.includes(sym) && out.length < 8) out.push(sym);
    }
    return out;
  }

  function isCryptoSymbol(sym) {
    if (FIN_CRYPTO_BASES.includes(sym)) return true;
    return FIN_CRYPTO_QUOTES.some(q => sym.length > q.length + 1 && sym.endsWith(q));
  }

  function hashStr(str) {
    let h = 2166136261;
    for (let i = 0; i < str.length; i++) h = Math.imul(h ^ str.charCodeAt(i), 16777619);
    return h >>> 0;
  }

  function financeSymbolColor(sym) {
    if (sym.startsWith('BTC')) return rgb565(247, 147, 26);
    if (sym.startsWith('ETH')) return rgb565(98, 126, 234);
    if (sym.startsWith('SOL')) return rgb565(153, 69, 255);
    if (sym.startsWith('BNB')) return rgb565(243, 186, 47);
    if (sym.startsWith('XRP')) return rgb565(35, 41, 47);
    if (sym.startsWith('DOGE')) return rgb565(194, 166, 51);
    const palette = [rgb565(60, 130, 246), rgb565(16, 185, 129), rgb565(236, 72, 153), rgb565(245, 158, 11)];
    return palette[hashStr(sym) & 3];
  }

  function finFormatFixed(v, decimals, withSign) {
    if (!Number.isFinite(v)) return '--';
    const neg = v < 0;
    const av = Math.abs(v);
    const scale = Math.pow(10, decimals);
    const scaled = Math.round(av * scale);
    const ip = Math.floor(scaled / scale);
    const fp = scaled % scale;
    const digits = String(ip);
    let out = '';
    for (let i = 0; i < digits.length; i++) {
      if (i > 0 && (digits.length - i) % 3 === 0) out += ',';
      out += digits[i];
    }
    if (withSign) out = (neg ? '-' : '+') + out;
    else if (neg) out = '-' + out;
    if (decimals > 0) out += '.' + String(fp).padStart(decimals, '0');
    return out;
  }

  function makeSampleQuote(sym) {
    const price = FIN_SAMPLE_PRICES[sym] ?? (20 + (hashStr(sym) % 48000) / 100);
    const seed = (hashStr(sym) % 1000) / 1000;
    const points = [];
    for (let i = 0; i < 23; i++) {
      const t = i / 23;
      const wave = Math.sin((i + seed * 8) * 0.75) * 3.2 + Math.sin((i * 0.41 + seed) * 2.3) * 1.3;
      points.push(price * (1 + ((t - 0.5) * 8 + wave) / 100));
    }
    points.push(price);
    const first = points[0];
    return {
      valid: true, price,
      change_abs: price - first,
      change_pct: first ? (price - first) / first * 100 : 0,
      points,
    };
  }

  function ensureFinanceQuotes() {
    const f = state.finance;
    for (const sym of f.symbols) {
      if (!f.quotes[sym]) f.quotes[sym] = makeSampleQuote(sym);
    }
  }

  async function fetchFinanceQuoteLive(sym) {
    if (isCryptoSymbol(sym)) {
      const hasQuote = FIN_CRYPTO_QUOTES.some(q => sym.length > q.length + 1 && sym.endsWith(q));
      const pair = hasQuote ? sym : sym + 'USDT';
      const r = await fetch(`https://data-api.binance.vision/api/v3/klines?symbol=${encodeURIComponent(pair)}&interval=1h&limit=24`);
      if (!r.ok) throw new Error('HTTP ' + r.status);
      const arr = await r.json();
      if (!Array.isArray(arr) || arr.length < 2) throw new Error('no klines');
      const points = arr.map(row => parseFloat(row[4])).filter(v => Number.isFinite(v));
      if (points.length < 2) throw new Error('no klines');
      const firstOpen = parseFloat(arr[0][1]);
      const price = points[points.length - 1];
      return {
        valid: true, price,
        change_abs: price - firstOpen,
        change_pct: firstOpen > 0 ? (price - firstOpen) / firstOpen * 100 : 0,
        points,
      };
    }
    const qr = await fetch(`http://qt.gtimg.cn/q=us${encodeURIComponent(sym)}`);
    if (!qr.ok) throw new Error('HTTP ' + qr.status);
    const txt = await qr.text();
    const qa = txt.indexOf('="');
    if (qa < 0) throw new Error('quote parse');
    const qb = txt.indexOf('"', qa + 2);
    if (qb < 0) throw new Error('quote parse');
    const f = txt.slice(qa + 2, qb).split('~');
    const price = parseFloat(f[3]);
    const prev = parseFloat(f[4]);
    if (!Number.isFinite(price)) throw new Error('quote parse');
    let change = parseFloat(f[31]);
    let pct = parseFloat(f[32]);
    if (!Number.isFinite(change)) change = price - prev;
    if (!Number.isFinite(pct)) pct = prev > 0 ? (price - prev) / prev * 100 : 0;
    const exch = f[2];
    const points = [];
    if (exch) {
      try {
        const kr = await fetch(`http://proxy.finance.qq.com/ifzqgtimg/appstock/app/fqkline/get?param=us${encodeURIComponent(exch)},day,,,24,qfq`);
        if (kr.ok) {
          const kd = await kr.json();
          const rows = kd && kd.data && kd.data['us' + exch] && kd.data['us' + exch].day;
          if (Array.isArray(rows)) {
            for (const row of rows) {
              const v = parseFloat(row[2]);
              if (Number.isFinite(v) && v > 0 && points.length < 24) points.push(v);
            }
          }
        }
      } catch (e) { /* keep quote without chart */ }
    }
    return { valid: true, price, change_abs: change, change_pct: pct, points };
  }

  async function fetchFinanceLive() {
    ensureFinanceQuotes();
    const list = state.finance.symbols.slice();
    if (!list.length) {
      toast('No symbols configured');
      return;
    }
    toast('Fetching live quotes…');
    const results = await Promise.all(list.map(async sym => {
      try { return [sym, await fetchFinanceQuoteLive(sym)]; }
      catch (e) { return [sym, null]; }
    }));
    let ok = 0;
    for (const [sym, q] of results) {
      if (q) { state.finance.quotes[sym] = q; ok++; }
    }
    state.finance.source = ok === 0 ? 'sample' : (ok === list.length ? 'live' : 'mixed');
    state.finance.lastRefresh = Date.now();
    toast(ok ? `Live quotes: ${ok}/${list.length}` : 'Live fetch unavailable; sample quotes kept');
    renderAll();
  }

  function renderFinance() {
    const f = state.finance, c = f.colors;
    if (!f.symbols.length) { renderMessage(['Finance', 'No symbols configured']); return; }
    ensureFinanceQuotes();
    let idx = (f.stay >= 0 && f.stay < f.symbols.length) ? f.stay : f.current;
    idx = ((idx % f.symbols.length) + f.symbols.length) % f.symbols.length;
    const sym = f.symbols[idx];
    const q = f.quotes[sym] || makeSampleQuote(sym);
    const reg = FONT_ID.AutomateRegular, light = FONT_ID.AutomateLight;

    fillScreen(c.bg);
    fillRoundRect(8, 8, 224, 130, 10, c.quotes_bg);
    drawRoundRect(8, 8, 224, 130, 10, c.border);
    fillRoundRect(8, 144, 224, 88, 10, c.chart_bg);
    drawRoundRect(8, 144, 224, 88, 10, c.border);

    let badgeColor = c.badge, badgeText = c.badge_text;
    if (c.badge_auto) {
      badgeColor = financeSymbolColor(sym);
      const lightBadge = sym.startsWith('BTC') || sym.startsWith('BNB') || sym.startsWith('DOGE');
      badgeText = lightBadge ? rgb565(10, 16, 30) : rgb565(245, 248, 255);
    }
    const rowGap = clamp(Number.isFinite(f.row_gap) ? f.row_gap : 4, 0, 10);
    const headerTop = 17, headerH = 30;
    fillCircle(32, 32, 15, badgeColor);
    const badge = sym[0] || '?';
    const bw = renderStyled(false, reg, 22, 0, 0, 0, badge, 0, badgeColor);
    renderStyled(true, reg, 22, 0, Math.floor(32 - bw / 2), 21, badge, badgeText, badgeColor);

    let symSize = 18;
    while (symSize > 10 && renderStyled(false, reg, symSize, 0, 0, 0, sym, 0, c.quotes_bg) > 118) symSize--;
    renderStyled(true, reg, symSize, 0, 56, headerTop + Math.floor((headerH - symSize) / 2), sym, c.symbol, c.quotes_bg);

    const t = localParts();
    const clock = `${String(t.hour).padStart(2, '0')}:${String(t.min).padStart(2, '0')}`;
    const cw = renderStyled(false, light, 16, 0, 0, 0, clock, 0, c.quotes_bg);
    renderStyled(true, light, 16, 0, 224 - cw, headerTop + Math.floor((headerH - 16) / 2), clock, c.clock, c.quotes_bg);

    const priceStr = q.valid ? finFormatFixed(q.price, q.price < 1 ? 4 : 2, false) : '--';
    const priceTop = headerTop + headerH + rowGap;
    const lowerRowsH = 89 - 3 * rowGap;
    let priceSize = 42;
    while (priceSize > 12 && renderStyled(false, reg, priceSize, 0, 0, 0, priceStr, 0, c.quotes_bg) > 212) priceSize--;
    let lowerSum = lowerRowsH - priceSize;
    if (lowerSum < 16) {
      let maxPriceH = Math.max(8, lowerRowsH - 16);
      if (priceSize > maxPriceH) priceSize = maxPriceH;
      lowerSum = Math.max(2, lowerRowsH - priceSize);
    }
    let pctSize = Math.round(20 * lowerSum / 35);
    if (pctSize >= lowerSum) pctSize = lowerSum > 1 ? lowerSum - 1 : 1;
    let absSize = Math.max(1, lowerSum - pctSize);
    renderStyled(true, reg, priceSize, 0, 14, priceTop, priceStr, c.price, c.quotes_bg);

    const pctY = priceTop + priceSize + rowGap;
    const absY = pctY + pctSize + rowGap;
    if (q.valid) {
      const chg = q.change_abs < 0 ? c.down : c.up;
      const pctStr = finFormatFixed(q.change_pct, 1, true) + '%';
      const absStr = finFormatFixed(q.change_abs, 2, true);
      const pw = renderStyled(false, reg, pctSize, 0, 0, 0, pctStr, 0, c.quotes_bg);
      renderStyled(true, reg, pctSize, 0, 224 - pw, pctY, pctStr, chg, c.quotes_bg);
      const aw = renderStyled(false, light, absSize, 0, 0, 0, absStr, 0, c.quotes_bg);
      renderStyled(true, light, absSize, 0, 224 - aw, absY, absStr, chg, c.quotes_bg);

      const cx0 = 11, cx1 = 228, cy0 = 149, cy1 = 226;
      for (let k = 1; k < 4; k++) {
        const x = cx0 + Math.floor((cx1 - cx0) * k / 4);
        drawFastVLine(x, cy0, cy1 - cy0 + 1, c.grid);
      }
      for (let k = 1; k < 3; k++) {
        const y = cy0 + Math.floor((cy1 - cy0) * k / 3);
        drawFastHLine(cx0, y, cx1 - cx0 + 1, c.grid);
      }
      if (q.points && q.points.length >= 2) {
        let lo = q.points[0], hi = q.points[0];
        for (const v of q.points) { if (v < lo) lo = v; if (v > hi) hi = v; }
        if (hi - lo < 1e-9) { hi += 1; lo -= 1; }
        let px = -1, py = -1;
        for (let i = 0; i < q.points.length; i++) {
          const x = Math.round(cx0 + (cx1 - cx0) * i / (q.points.length - 1));
          const tt = (q.points[i] - lo) / (hi - lo);
          const y = Math.round(cy1 - tt * (cy1 - cy0));
          if (px >= 0) {
            drawLine(px, py, x, y, chg);
            drawLine(px, py + 1, x, y + 1, chg);
            drawLine(px + 1, py, x + 1, y, chg);
          }
          px = x; py = y;
        }
      }
    } else {
      renderStyled(true, light, 12, 0, 86, 170, 'loading...', c.muted, c.chart_bg);
    }
    renderStyled(true, light, 16, 0, 16, 206, isCryptoSymbol(sym) ? '24h' : '24d', c.range, null);
  }

  function renderMessage(lines) {
    const bg = state.style.bg;
    fillScreen(bg);
    const f = FONT_ID.Alibaba20;
    let y = 84;
    for (const line of lines) {
      if (!line) continue;
      const w = renderStyled(false, f, 13, 0, 0, 0, line, 0xFFFF, bg);
      renderStyled(true, f, 13, 0, Math.floor((W - w) / 2), y, line, 0xFFFF, bg);
      y += 24;
    }
  }

  function present() {
    const d = img.data;
    for (let i = 0; i < W * H; i++) {
      const c = fb[i];
      d[i * 4] = Math.round(((c >> 11) & 31) * 255 / 31);
      d[i * 4 + 1] = Math.round(((c >> 5) & 63) * 255 / 63);
      d[i * 4 + 2] = Math.round((c & 31) * 255 / 31);
      d[i * 4 + 3] = 255;
    }
    ctx.putImageData(img, 0, 0);
  }

  function currentBrightness() {
    const s = state.settings;
    let target = s.brt;
    if (s.nen) {
      const h = localParts().hour;
      const night = s.nstart <= s.nend ? (h >= s.nstart && h < s.nend) : (h >= s.nstart || h < s.nend);
      if (night) target = s.nb2;
    }
    return clamp(target, 0, 100);
  }

  function tickSimApps(now) {
    const a = state.apps;
    if (a.mode === 1 && now >= a.nextSwitch) {
      a.app = a.app ? 0 : 1;
      a.nextSwitch = now + a.cycle_s * 1000;
      const sel = $('simAppChoice');
      if (sel && document.activeElement !== sel) sel.value = String(a.app);
    }
  }

  function tickSimFinance(now) {
    const f = state.finance;
    if (!f.symbols.length) return;
    if (f.stay < 0 && now >= f.nextCycle) {
      f.current = (f.current + 1) % f.symbols.length;
      f.nextCycle = now + f.cycle_s * 1000;
    }
    if (state.apps.app === 1 && (f.source === 'live' || f.source === 'mixed') &&
        now - f.lastRefresh >= f.refresh_min * 60000) {
      f.lastRefresh = now;
      fetchFinanceLive();
    }
  }

  function renderAll() {
    const now = Date.now();
    if (!state.recovery && state.screenMode === 'normal') {
      tickSimApps(now);
      tickSimFinance(now);
    }
    ensureFinanceQuotes();
    if (state.recovery) {
      fillScreen(0x0000);
    } else if (state.screenMode === 'message') {
      renderMessage(state.messageLines);
    } else if (state.screenMode === 'off') {
      fillScreen(0x0000);
    } else if (state.apps.app === 1) {
      renderFinance();
    } else {
      renderUI();
    }
    present();
    const br = currentBrightness();
    canvas.style.filter = br < 100 ? `brightness(${Math.max(0, br) / 100})` : 'none';
    updateStatusLine();
  }

  // ---------------------------------------------------------------- state / UI helpers

  function updateStatusLine() {
    const t = localParts();
    const timeStr = `${String(t.hour).padStart(2, '0')}:${String(t.min).padStart(2, '0')}:${String(t.sec).padStart(2, '0')}`;
    const ip = state.wifi.ap ? '192.168.4.1 (AP)' : state.wifi.ip;
    const appName = state.apps.app === 1 ? 'Finance' : 'Weather';
    const source = state.apps.app === 1 ? `finance ${state.finance.source}` : `weather ${state.weatherSource}`;
    $('statusLine').textContent = `${ip} · ${appName} · ${source} · ${timeStr} · v${FW_VERSION}`;
    $('simTime').textContent = timeStr;
    populateSimDevice();
  }

  function updateBanner() {
    const b = $('banner');
    if (state.recovery) {
      b.hidden = false;
      b.textContent = `Recovery mode: ${state.wifi.apSsid} AP + web server running, display skipped. Click Power cycle to boot normally.`;
    } else if (state.wifi.ap) {
      b.hidden = false;
      b.textContent = `Setup mode: join Wi-Fi "${state.wifi.apSsid}" and open http://192.168.4.1/`;
    } else {
      b.hidden = true;
    }
    $('netState').textContent = state.recovery ? `Recovery AP (${state.wifi.apSsid})` :
      state.wifi.ap ? `AP mode (${state.wifi.apSsid})` : `Connected to ${state.settings.ssid} · ${state.wifi.ip}`;
  }

  const SIM_MODE_TABS = {
    core: ['general', 'preview', 'network', 'files', 'firmware', 'device'],
    weather: ['style', 'data'],
    finance: ['finance', 'finstyle'],
  };
  const simModeLast = { core: 'general', weather: 'style', finance: 'finance' };
  let simMode = 'core';
  let simInfoSub = 'device';

  function simTabSlug(mode, tab) {
    if (mode === 'finance') {
      if (tab === 'finance') return 'source';
      if (tab === 'finstyle') return 'style';
    }
    return tab;
  }
  function simTabFromSlug(mode, slug) {
    if (mode === 'finance') {
      if (slug === 'source' || slug === 'finance') return 'finance';
      if (slug === 'style') return 'finstyle';
    }
    return slug;
  }

  function updateSimUrl(mode, tab, sub) {
    let hash = '#' + mode + '/' + simTabSlug(mode, tab);
    if (mode === 'core' && tab === 'device' && sub) hash += '/' + sub;
    if (location.hash !== hash) {
      try { history.replaceState(null, '', hash); }
      catch (e) { location.hash = hash; }
    }
  }

  function parseSimLocation() {
    const parts = location.hash.replace(/^#\/?/, '').split('/').filter(Boolean);
    const mode = parts[0];
    if (!SIM_MODE_TABS[mode]) return null;
    const slugTab = parts[1] ? simTabFromSlug(mode, parts[1]) : null;
    const tab = (slugTab && SIM_MODE_TABS[mode].includes(slugTab)) ? slugTab : null;
    let sub = null;
    if (mode === 'core' && tab === 'device' && ['device', 'ntp', 'weather'].includes(parts[2])) sub = parts[2];
    return { mode, tab, sub };
  }

  function showMode(mode, tab, sub) {
    if (!SIM_MODE_TABS[mode]) return;
    simMode = mode;
    document.querySelectorAll('.modebtn').forEach(b => b.classList.toggle('active', b.dataset.mode === mode));
    document.querySelectorAll('.tabbtn').forEach(b => b.classList.toggle('hidden', !SIM_MODE_TABS[mode].includes(b.dataset.tab)));
    const target = (tab && SIM_MODE_TABS[mode].includes(tab)) ? tab : (simModeLast[mode] || SIM_MODE_TABS[mode][0]);
    showTab(target, { sub });
  }

  function showTab(name, opts) {
    if (!SIM_MODE_TABS[simMode] || !SIM_MODE_TABS[simMode].includes(name)) return;
    simModeLast[simMode] = name;
    document.querySelectorAll('.tabpanel').forEach(p => p.classList.toggle('active', p.id === 'tab-' + name));
    document.querySelectorAll('.tabbtn').forEach(b => b.classList.toggle('active', b.dataset.tab === name));
    let sub = null;
    if (name === 'device') {
      if (opts && opts.sub) simInfoSub = opts.sub;
      sub = simInfoSub || 'device';
      showInfoSub(sub, { noUrl: true });
    }
    if (!(opts && opts.noUrl)) updateSimUrl(simMode, name, sub);
    if (typeof window.previewSetActive === 'function') window.previewSetActive(name === 'preview');
  }

  function showInfoSub(name, opts) {
    const root = $('tab-device');
    if (!root) return;
    simInfoSub = name;
    root.querySelectorAll('.subtabbtn').forEach(b => b.classList.toggle('active', b.dataset.subtab === name));
    root.querySelectorAll('.subtabpanel').forEach(p => p.classList.toggle('active', p.id === 'info-sub-' + name));
    if (!(opts && opts.noUrl)) updateSimUrl(simMode, 'device', name);
  }

  function syncSimLocation() {
    const loc = parseSimLocation();
    if (loc) showMode(loc.mode, loc.tab, loc.sub);
    else showMode('core');
  }

  function applySimTitle() {
    const title = 'SmallTV Ultra - Mutli-App simulator ' + FW_VERSION;
    document.title = title;
    const h = $('simTitle');
    if (h) h.textContent = title;
  }

  function shouldApOnBoot() {
    return state.apForced || !state.settings.ssid || /fail/i.test(state.settings.ssid);
  }

  function bootMessage() {
    state.screenMode = 'message';
    state.messageLines = ['SmallTV Ultra Alt', 'v' + FW_VERSION, 'starting...'];
    updateBanner();
    renderAll();
    setTimeout(() => {
      if (state.recovery) { renderAll(); return; }
      if (shouldApOnBoot()) {
        state.wifi.ap = true;
        state.wifi.connected = false;
        state.messageLines = ['Wi-Fi setup mode', state.wifi.apSsid, 'open http://192.168.4.1'];
        updateBanner();
        renderAll();
      } else {
        state.wifi.ap = false;
        state.wifi.connected = true;
        state.screenMode = 'message';
        state.messageLines = ['Connected', state.wifi.ip, 'Loading weather...'];
        updateBanner();
        renderAll();
        setTimeout(() => { state.screenMode = 'normal'; renderAll(); }, 5000);
      }
    }, 900);
  }

  function enterApMode() {
    state.apForced = true;
    state.wifi.ap = true;
    state.wifi.connected = false;
    state.screenMode = 'message';
    state.messageLines = ['Wi-Fi setup mode', state.wifi.apSsid, 'open http://192.168.4.1'];
    updateBanner();
    renderAll();
  }

  function rebootDevice() {
    state.recovery = false;
    state.apForced = false;
    state.bootCount = 0;
    state.lastBootMs = Date.now();
    state.wifi.ap = false;
    state.wifi.connected = false;
    saveSettings();
    bootMessage();
  }

  function powerCycle() {
    const now = Date.now();
    if (state.recovery) {
      state.bootCount = 0;
      state.recovery = false;
      state.apForced = false;
      state.lastBootMs = now;
      state.wifi.ap = false;
      state.wifi.connected = false;
      updateBanner();
      bootMessage();
      return;
    }
    if (now - state.lastBootMs < 60000) state.bootCount++;
    else state.bootCount = 1;
    state.lastBootMs = now;
    state.apForced = false;
    state.wifi.ap = false;
    state.wifi.connected = false;
    if (state.bootCount >= 3) {
      state.recovery = true;
      state.wifi.ap = true;
      state.wifi.connected = false;
      state.screenMode = 'off';
      updateBanner();
      renderAll();
    } else {
      bootMessage();
    }
  }

  // ---------------------------------------------------------------- style controls

  function buildThemeOptions() {
    const sel = $('themeSel');
    if (!sel) return;
    sel.innerHTML = '<option value="">Custom</option>' +
      THEMES.map(t => `<option value="${t.name}">${t.name}</option>`).join('');
    sel.value = THEMES.some(t => t.name === state.theme) ? state.theme : '';
  }

  function applyTheme() {
    const name = $('themeSel').value;
    if (!name) return;
    const theme = THEMES.find(t => t.name === name);
    if (!theme) return;
    state.style = normalizeStyle(JSON.parse(JSON.stringify(theme.style)));
    state.theme = name;
    localStorage.setItem(LS_STYLE, JSON.stringify(state.style));
    localStorage.setItem(LS_THEME, name);
    buildStyleControls();
    buildThemeOptions();
    toast('Theme applied: ' + name);
    renderAll();
  }

  function buildStyleControls() {
    const fonts = FONT_ORDER;
    let rows = '';
    for (const d of STYLE_DEFS) {
      const e = state.style[d.key];
      const opts = fonts.map((n, i) => { const id = FONT_IDS[i]; return `<option value="${id}"${id === e.f ? ' selected' : ''}>${n}</option>`; }).join('');
      rows += `<tr>
        <td>${d.label}</td>
        <td><select data-el="${d.key}" data-prop="f">${opts}</select></td>
        <td><input data-el="${d.key}" data-prop="s" type="number" min="${d.min}" max="${d.max}" value="${e.s}"> px</td>
        <td><select data-el="${d.key}" data-prop="w"><option value="0">normal</option><option value="1"${e.w ? ' selected' : ''}>bold</option></select></td>
        <td><input data-el="${d.key}" data-prop="c" type="color" value="${c565hex(e.c)}"></td>
        <td>${d.accent ? `<input id="st_accent" type="color" value="${c565hex(state.style.accent)}">` : '<span class="dim">—</span>'}</td>
      </tr>`;
    }
    rows += `<tr><td>Current icon</td><td class="dim">—</td>
      <td><input id="st_cur_icon" type="number" min="20" max="48" value="${state.style.cur_icon}"> px</td>
      <td class="dim">—</td><td class="dim">—</td><td class="dim">—</td></tr>`;
    rows += `<tr><td>Forecast icon</td><td class="dim">—</td>
      <td><input id="st_fc_icon" type="number" min="24" max="72" value="${state.style.fc_icon}"> px</td>
      <td class="dim">—</td><td class="dim">—</td><td class="dim">—</td></tr>`;
    rows += `<tr><td>Bottom margin</td><td class="dim">—</td>
      <td><input id="st_bottom_margin" type="number" min="0" max="20" value="${state.style.bottom_margin ?? 2}"> px</td>
      <td class="dim">—</td><td class="dim">—</td><td class="dim">—</td></tr>`;
    rows += `<tr><td>Grid lines</td><td class="dim">—</td><td class="dim">—</td><td class="dim">—</td>
      <td><input id="st_border" type="color" value="${c565hex(state.style.border)}"></td>
      <td class="dim">—</td></tr>`;
    rows += `<tr><td>Background</td><td class="dim">—</td><td class="dim">—</td><td class="dim">—</td>
      <td><input id="st_bg" type="color" value="${c565hex(state.style.bg)}"></td>
      <td class="dim">—</td></tr>`;
    const html = `<div class="tablewrap"><table class="styletable">
      <thead><tr><th>Element</th><th>Font</th><th>Size</th><th>Weight</th><th>Color</th><th>Accent</th></tr></thead>
      <tbody>${rows}</tbody></table></div>`;
    $('styleRows').innerHTML = html;
    $('styleRows').querySelectorAll('input,select').forEach(el => {
      el.addEventListener('input', readStyleControls);
      el.addEventListener('change', readStyleControls);
    });
  }

  function readStyleControls() {
    for (const d of STYLE_DEFS) {
      const e = state.style[d.key];
      const sel = document.querySelector(`#styleRows [data-el="${d.key}"][data-prop="f"]`);
      const si = document.querySelector(`#styleRows [data-el="${d.key}"][data-prop="s"]`);
      const sw = document.querySelector(`#styleRows [data-el="${d.key}"][data-prop="w"]`);
      const sc = document.querySelector(`#styleRows [data-el="${d.key}"][data-prop="c"]`);
      e.f = parseInt(sel.value, 10) || 0;
      e.s = parseInt(si.value, 10) || d.min;
      e.w = parseInt(sw.value, 10) ? 1 : 0;
      e.c = hex565(sc.value);
    }
    const acc = $('st_accent');
    if (acc) state.style.accent = hex565(acc.value);
    state.style.border = hex565($('st_border').value);
    state.style.bg = hex565($('st_bg').value);
    state.style.cur_icon = parseInt($('st_cur_icon').value, 10) || 42;
    state.style.fc_icon = parseInt($('st_fc_icon').value, 10) || 64;
    const bm = parseInt($('st_bottom_margin').value, 10);
    state.style.bottom_margin = Number.isFinite(bm) ? clamp(bm, 0, 20) : 2;
    normalizeStyle(state.style);
    localStorage.setItem(LS_STYLE, JSON.stringify(state.style));
    state.theme = '';
    localStorage.removeItem(LS_THEME);
    const themeSel = $('themeSel');
    if (themeSel) themeSel.value = '';
    renderAll();
  }

  function resetStyle() {
    state.style = clone(STYLE_DEFAULT);
    state.theme = THEMES.length ? THEMES[0].name : '';
    normalizeStyle(state.style);
    buildStyleControls();
    buildThemeOptions();
    localStorage.setItem(LS_STYLE, JSON.stringify(state.style));
    if (state.theme) localStorage.setItem(LS_THEME, state.theme);
    else localStorage.removeItem(LS_THEME);
    toast('Defaults restored');
    renderAll();
  }

  async function copyStyleJson() {
    const text = styleJsonText(state.style);
    try {
      await navigator.clipboard.writeText(text);
      toast('Style JSON copied');
    } catch (e) {
      toast(text);
    }
  }

  function downloadStyle() {
    const blob = new Blob([styleJsonText(state.style) + '\n'], { type: 'application/json' });
    const a = document.createElement('a');
    a.href = URL.createObjectURL(blob);
    a.download = 'smalltv-style.json';
    document.body.appendChild(a);
    a.click();
    a.remove();
    URL.revokeObjectURL(a.href);
    toast('Style JSON downloaded');
  }

  async function loadStyleFile() {
    const f = $('st_file').files[0];
    if (!f) { toast('Choose a style .json first'); return; }
    try {
      const data = JSON.parse(await f.text());
      state.style = normalizeStyle(data);
      state.theme = '';
      localStorage.setItem(LS_STYLE, JSON.stringify(state.style));
      localStorage.removeItem(LS_THEME);
      buildStyleControls();
      buildThemeOptions();
      toast('Style loaded from ' + f.name);
      renderAll();
    } catch (e) {
      toast('Invalid style JSON');
    }
  }

  async function uploadStyleToDevice() {
    let host = $('devHost').value.trim() || '192.168.10.13';
    if (!/^https?:\/\//.test(host)) host = 'http://' + host;
    host = host.replace(/\/+$/, '');
    const fd = new FormData();
    fd.append('style', new Blob([styleJsonText(state.style)], { type: 'application/json' }), 'smalltv-style.json');
    try {
      await fetch(host + '/api/style/upload', { method: 'POST', body: fd, mode: 'no-cors' });
      toast('Style upload sent to ' + host + ' (response hidden cross-origin)');
    } catch (e) {
      toast('Style upload failed: ' + e.message);
    }
  }

  // ---------------------------------------------------------------- weather / settings

  function readSettingsFromInputs() {
    const s = state.settings;
    s.ssid = $('ssid').value.trim();
    s.pass = $('pass').value;
    s.lat = parseFloat($('lat').value);
    s.lon = parseFloat($('lon').value);
    s.unit = parseInt($('unit').value, 10) ? 1 : 0;
    s.refresh = clamp(parseInt($('refresh').value, 10) || 20, 5, 240);
    s.brt = clamp(parseInt($('brt').value, 10) || 0, 0, 100);
    s.nen = $('nen').checked ? 1 : 0;
    s.nstart = parseInt($('nstart').value, 10) || 0;
    s.nend = parseInt($('nend').value, 10) || 0;
    s.nb2 = clamp(parseInt($('nb2').value, 10) || 0, 0, 100);
    s.tzm = $('tzm').checked ? 1 : 0;
    s.tzo = parseFloat($('tzo').value) || 0;
    saveSettings();
  }

  function fillSettingsControls() {
    const s = state.settings;
    $('ssid').value = s.ssid;
    $('pass').value = s.pass;
    $('cityLabel').textContent = s.city || 'not set';
    $('lat').value = s.lat;
    $('lon').value = s.lon;
    $('unit').value = s.unit;
    $('refresh').value = s.refresh;
    $('brt').value = s.brt;
    $('bv').textContent = s.brt;
    $('nen').checked = !!s.nen;
    $('nstart').value = s.nstart;
    $('nend').value = s.nend;
    $('nb2').value = s.nb2;
    $('tzm').checked = !!s.tzm;
    $('tzo').value = s.tzo;
  }

  function onTimeInput() {
    readSettingsFromInputs();
    $('bv').textContent = state.settings.brt;
    renderAll();
  }

  function applySimSettings() {
    readSettingsFromInputs();
    renderAll();
    toast('Applied: OK');
  }

  function saveSettings() {
    localStorage.setItem(LS_SETTINGS, JSON.stringify(state.settings));
  }

  function loadSaved() {
    try {
      const st = JSON.parse(localStorage.getItem(LS_STYLE) || 'null');
      if (st) {
        state.style = normalizeStyle(st);
        const th = localStorage.getItem(LS_THEME) || '';
        state.theme = THEMES.some(t => t.name === th) ? th : '';
      } else {
        state.theme = THEMES.length ? THEMES[0].name : '';
      }
    } catch (e) { state.style = clone(STYLE_DEFAULT); state.theme = ''; }
    try {
      const s = JSON.parse(localStorage.getItem(LS_SETTINGS) || 'null');
      if (s) Object.assign(state.settings, s);
    } catch (e) { /* ignore */ }
    try {
      const f = JSON.parse(localStorage.getItem(LS_FINANCE) || 'null');
      if (f) {
        const syms = Array.isArray(f.symbols) ? f.symbols.map(canonicalSymbol).filter(Boolean).slice(0, 8) : [];
        if (syms.length) state.finance.symbols = syms;
        if (Number.isFinite(f.cycle_s)) state.finance.cycle_s = clamp(f.cycle_s, 3, 60);
        if (Number.isFinite(f.refresh_min)) state.finance.refresh_min = clamp(f.refresh_min, 1, 60);
        if (!Number.isFinite(f.row_gap) && f.refresh_min === 5) state.finance.refresh_min = 10;
        if (Number.isFinite(f.row_gap)) state.finance.row_gap = clamp(f.row_gap, 0, 10);
        if (f.colors && f.colors.panel !== undefined) {
          if (f.colors.quotes_bg === undefined) f.colors.quotes_bg = f.colors.panel;
          if (f.colors.chart_bg === undefined) f.colors.chart_bg = f.colors.panel;
          delete f.colors.panel;
        }
        state.finance.colors = Object.assign({}, FIN_COLOR_DEFAULT, f.colors || {});
        state.finance.stay = (f.stay >= 0 && f.stay < state.finance.symbols.length) ? f.stay : -1;
      }
    } catch (e) { /* ignore */ }
    try {
      const a = JSON.parse(localStorage.getItem(LS_APPS) || 'null');
      if (a) {
        state.apps.mode = a.mode ? 1 : 0;
        state.apps.app = a.app ? 1 : 0;
        if (Number.isFinite(a.cycle_s)) state.apps.cycle_s = clamp(a.cycle_s, 5, 3600);
      }
    } catch (e) { /* ignore */ }
    state.finance.current = 0;
    state.finance.nextCycle = Date.now() + state.finance.cycle_s * 1000;
    state.finance.lastRefresh = Date.now();
    state.apps.nextSwitch = Date.now() + state.apps.cycle_s * 1000;
    ensureFinanceQuotes();
    state.weather = sampleWeather();
  }

  async function fetchWeather() {
    readSettingsFromInputs();
    const lat = state.settings.lat, lon = state.settings.lon;
    if (!Number.isFinite(lat) || !Number.isFinite(lon)) {
      toast('Enter valid latitude and longitude');
      return;
    }
    toast('Fetching Open-Meteo…');
    try {
      const url = `https://api.open-meteo.com/v1/forecast?latitude=${lat}&longitude=${lon}` +
        `&current=temperature_2m,weather_code,is_day` +
        `&daily=weather_code,temperature_2m_max,temperature_2m_min&forecast_days=4&timezone=auto`;
      const r = await fetch(url);
      if (!r.ok) throw new Error('HTTP ' + r.status);
      const d = await r.json();
      const days = [];
      for (let i = 0; i < 4; i++) {
        const idx = i;
        const ds = d.daily.time[idx] || d.daily.time[d.daily.time.length - 1];
        const dt = new Date(ds + 'T12:00:00Z');
        days.push({
          icon: wmoToIcon(d.daily.weather_code[idx] ?? 3),
          tmax: Math.round(d.daily.temperature_2m_max[idx] ?? 0),
          tmin: Math.round(d.daily.temperature_2m_min[idx] ?? 0),
          wday: dt.getUTCDay(),
        });
      }
      state.weather = {
        valid: true,
        curIcon: wmoToIcon(d.current.weather_code ?? 3),
        curTemp: Math.round(d.current.temperature_2m ?? 0),
        utcOffsetSec: d.utc_offset_seconds ?? 0,
        days,
      };
      state.weatherSource = 'Open-Meteo';
      $('weatherSource').textContent = state.weatherSource;
      toast(`Updated ${new Date().toLocaleTimeString()}`);
      saveSettings();
      renderAll();
    } catch (e) {
      toast('Fetch failed: ' + e.message + ' (sample data kept)');
    }
  }

  function useSampleWeather() {
    state.weather = sampleWeather();
    state.weatherSource = 'sample';
    $('weatherSource').textContent = state.weatherSource;
    toast('Using built-in sample weather');
    renderAll();
  }

  async function searchCity() {
    const q = $('q').value.trim();
    if (!q) return;
    $('results').textContent = 'Searching…';
    try {
      const r = await fetch('https://geocoding-api.open-meteo.com/v1/search?name=' +
        encodeURIComponent(q) + '&count=5&language=en&format=json');
      const data = await r.json();
      const arr = data.results || [];
      if (!arr.length) { $('results').textContent = 'No match'; return; }
      $('results').innerHTML = '';
      arr.forEach(x => {
        const row = document.createElement('div');
        row.className = 'res';
        row.textContent = `${x.name}${x.admin1 ? ', ' + x.admin1 : ''}${x.country ? ', ' + x.country : ''} [${x.latitude.toFixed(2)}, ${x.longitude.toFixed(2)}]`;
        row.onclick = () => {
          state.settings.lat = x.latitude;
          state.settings.lon = x.longitude;
          state.settings.city = x.name + (x.country ? ', ' + x.country : '');
          $('lat').value = x.latitude;
          $('lon').value = x.longitude;
          $('cityLabel').textContent = state.settings.city;
          $('results').innerHTML = '';
          saveSettings();
          fetchWeather();
        };
        $('results').appendChild(row);
      });
    } catch (e) {
      $('results').textContent = 'Search failed: ' + e.message;
    }
  }

  function scanWifi() {
    const nets = [
      { s: state.settings.ssid || 'planetfuse', r: -52, e: 1 },
      { s: 'Cafe Guest', r: -67, e: 0 },
      { s: 'Home-2.4G', r: -71, e: 1 },
      { s: 'fail-network', r: -80, e: 0 },
    ];
    $('aps').innerHTML = '';
    nets.forEach(n => {
      const row = document.createElement('div');
      row.className = 'res';
      row.textContent = `${n.s}${n.e ? ' 🔒' : ''} (${n.r} dBm)`;
      row.onclick = () => { $('ssid').value = n.s; $('aps').innerHTML = ''; };
      $('aps').appendChild(row);
    });
  }

  function saveWifi() {
    readSettingsFromInputs();
    if (!state.settings.ssid || /fail/i.test(state.settings.ssid)) {
      enterApMode();
      return;
    }
    state.apForced = false;
    state.wifi.ap = false;
    state.wifi.connected = true;
    state.wifi.ip = '192.168.10.13';
    updateBanner();
    state.screenMode = 'message';
    state.messageLines = ['Connecting Wi-Fi...', state.settings.ssid, ''];
    renderAll();
    setTimeout(() => {
      if (state.recovery) return;
      if (state.wifi.ap) { enterApMode(); return; }
      state.messageLines = ['Connected', state.wifi.ip, 'Loading weather...'];
      renderAll();
      setTimeout(() => { state.screenMode = 'normal'; renderAll(); }, 5000);
    }, 700);
  }

  function showPicked(inp) {
    const span = $(inp.id + 'Name');
    if (!span) return;
    const fs = inp.files;
    const empty = !fs || !fs.length;
    span.textContent = empty ? '' : (fs.length === 1 ? fs[0].name : fs.length + ' files selected');
    span.hidden = empty;
  }

  function simulateUpload() {
    const f = $('fw').files[0];
    if (!f) { toast('Choose a .bin file first'); return; }
    const reader = new FileReader();
    reader.onload = () => {
      const buf = new Uint8Array(reader.result);
      if (buf.length > 532480) {
        toast(`Update failed: Not Enough Space (${buf.length} bytes > 532480)`);
        return;
      }
      if (buf.length <= 0x1000 || buf[0] !== 0xE9 || buf[0x1000] !== 0xE9) {
        toast('Update failed: rejected (not a combined eboot+app image)');
        return;
      }
      toast(`Uploading ${f.name} (${Math.round(f.size / 1024)} KB)…`);
      setTimeout(() => {
        toast('Firmware uploaded');
        rebootDevice();
      }, 900);
    };
    reader.onerror = () => { toast('Read failed'); };
    reader.readAsArrayBuffer(f);
  }

  function escHtml(v) { return String(v).replace(/[&<>"']/g, c => '&#' + c.charCodeAt(0) + ';'); }
  function fmt(n) { return n >= 1048576 ? (n / 1048576).toFixed(2) + ' MiB' : n >= 1024 ? (n / 1024).toFixed(1) + ' KiB' : n + ' B'; }
  const SIM_BOOT_MS = Date.now();

  function fmtSimUptime(sec) {
    sec = Math.max(0, Math.floor(sec));
    const h = Math.floor(sec / 3600), m = Math.floor((sec % 3600) / 60), s = sec % 60;
    return h ? `${h}h ${m}m ${s}s` : (m ? `${m}m ${s}s` : `${s}s`);
  }

  function populateSimFiles() {
    const tbody = $('simFilesList');
    if (!tbody) return;
    const fontSizes = Object.fromEntries(FONT_ORDER.map(n => [n, b64Bytes(SIM_ASSETS.fonts[n] || '').byteLength]));
    const rows = [
      ['/alt.json', 210], ['/config.json', 480], ['/config/finance/config.json', 460],
      ['/apps/weather/icons/alt_icons.bin', 29024],
      ['/apps/common/index.html.gz', 1400], ['/apps/common/css/app.css.gz', 2387],
      ['/apps/common/js/app.js.gz', 6655], ['/apps/common/js/help.js.gz', 3771],
      ['/apps/weather/tabs/style.html.gz', 311], ['/apps/weather/tabs/data.html.gz', 190],
      ['/apps/weather/js/style-app.js.gz', 2445], ['/apps/weather/js/data-app.js.gz', 360],
      ['/apps/finance/js/finance-app.js.gz', 1755],
      ...FONT_ORDER.filter(n => fontSizes[n]).map(n => [`/apps/common/fonts/${n}.vlw`, fontSizes[n]]),
    ];
    tbody.innerHTML = rows.map(([n, sz]) => `<tr><td>${escHtml(n)}</td><td>${fmt(sz)}</td></tr>`).join('');
  }

  function populateSimDevice() {
    if (!$('dvIp')) return;
    const t = localParts();
    const timeStr = `${String(t.hour).padStart(2, '0')}:${String(t.min).padStart(2, '0')}:${String(t.sec).padStart(2, '0')}`;
    const dateStr = `${String(t.year).padStart(4, '0')}-${String(t.month).padStart(2, '0')}-${String(t.day).padStart(2, '0')}`;
    const app = state.apps.app === 1 ? 'Finance' : 'Weather clock';
    $('dvApp').textContent = app + (state.apps.mode === 1 ? ` · cycling every ${state.apps.cycle_s} s` : '');
    $('dvIp').textContent = state.wifi.ap ? '192.168.4.1' : state.wifi.ip;
    $('dvRssi').textContent = state.wifi.ap ? 'AP mode' : '-64 dBm (simulated)';
    $('dvHeap').textContent = '~19,000 B (simulated)';
    $('dvTime').textContent = `${dateStr} ${timeStr}`;
    $('dvVer').textContent = 'v' + FW_VERSION;
    $('dvUptime').textContent = fmtSimUptime((Date.now() - SIM_BOOT_MS) / 1000);
    $('dvSyncInt').textContent = '5 min';
    $('dvSyncDrift').textContent = '0 ms';
    $('dvSyncSkew').textContent = '0.00 ppm';
    $('dvSyncCount').textContent = '1';
    $('dvWxAt').textContent = timeStr;
    $('dvWxDur').textContent = '~120 ms (simulated)';
    $('dvWxRes').textContent = state.weatherSource === 'live' ? 'OK' : 'Simulated sample';
    $('dvWxSvc').textContent = 'HTTP · api.open-meteo.com:80';
    $('dvWxPath').textContent = '/v1/forecast';
    $('dvWxParams').textContent = `latitude=${Number(state.settings.lat).toFixed(4)}, longitude=${Number(state.settings.lon).toFixed(4)} · current=temperature_2m,weather_code,is_day · daily=weather_code,temperature_2m_max,temperature_2m_min · forecast_days=4 · timezone=auto`;
    $('dvWxTimeout').textContent = 'connect 1500 ms · HTTP 8000 ms';
    $('dvWxRefresh').textContent = state.settings.refresh + ' min';
    $('dvWxAge').textContent = state.weatherSource === 'live' ? 'live' : 'sample';
    $('dvWxCounts').textContent = 'simulated';
  }

  function persistFinance() { localStorage.setItem(LS_FINANCE, JSON.stringify(state.finance)); }
  function persistApps() { localStorage.setItem(LS_APPS, JSON.stringify(state.apps)); }

  function fillAppsControls() {
    if (!$('simAppMode')) return;
    $('simAppMode').value = String(state.apps.mode ?? 0);
    $('simAppChoice').value = String(state.apps.app ?? 0);
    $('simAppCycle').value = state.apps.cycle_s ?? 30;
  }

  function onAppsInput() {
    const a = state.apps;
    a.mode = parseInt($('simAppMode').value, 10) ? 1 : 0;
    a.app = parseInt($('simAppChoice').value, 10) ? 1 : 0;
    a.cycle_s = clamp(parseInt($('simAppCycle').value, 10) || 30, 5, 3600);
    a.nextSwitch = Date.now() + a.cycle_s * 1000;
    persistApps();
    renderAll();
  }

  function buildSimFinStay() {
    const sel = $('simFinStay');
    if (!sel) return;
    const cur = String(state.finance.stay ?? -1);
    sel.innerHTML = '<option value="-1">Cycle through all symbols</option>' +
      state.finance.symbols.map((n, i) => `<option value="${i}">Stay on ${n}</option>`).join('');
    sel.value = cur;
    if (sel.value !== cur) sel.value = '-1';
  }

  function buildSimFinColors() {
    const wrap = $('simFinColorRows');
    if (!wrap) return;
    const c = state.finance.colors;
    let rows = '';
    for (const [k, label] of FIN_COLOR_DEFS) {
      const v = (c[k] !== undefined) ? c[k] : FIN_COLOR_DEFAULT[k];
      rows += `<tr><td>${label}</td><td><input id="sim_fc_${k}" type="color" value="${c565hex(v)}" onchange="onFinanceColorInput()"></td></tr>`;
    }
    const auto = (c.badge_auto !== undefined) ? !!c.badge_auto : true;
    rows += `<tr><td>Badge auto colors</td><td><label><input id="sim_fin_badge_auto" type="checkbox"${auto ? ' checked' : ''} onchange="onFinanceColorInput()"> Auto per symbol</label></td></tr>`;
    wrap.innerHTML = `<div class="tablewrap"><table class="styletable"><thead><tr><th>Component</th><th>Color</th></tr></thead><tbody>${rows}</tbody></table></div>`;
  }

  function renderSimFinSymbols() {
    const list = $('simFinSymbolList');
    if (!list) return;
    const syms = state.finance.symbols;
    list.innerHTML = syms.map((sym, i) =>
      `<div class="finitem" role="option"><span>${escHtml(sym)}</span>` +
      `<button type="button" class="finitem-del" onclick="removeSimFinSymbol(${i})" title="Delete ${escHtml(sym)}" aria-label="Delete ${escHtml(sym)}">&times;</button></div>`
    ).join('');
  }

  function addSimFinSymbol() {
    const inp = $('simFinSymbolInput');
    if (!inp) return;
    const sym = canonicalSymbol(inp.value);
    inp.value = '';
    if (!sym) return;
    const f = state.finance;
    if (f.symbols.includes(sym)) { toast(sym + ' is already in the list'); return; }
    if (f.symbols.length >= 8) { toast('Maximum 8 symbols'); return; }
    f.symbols.push(sym);
    ensureFinanceQuotes();
    persistFinance();
    syncFinanceControls();
    renderAll();
  }

  function removeSimFinSymbol(index) {
    const f = state.finance;
    if (index < 0 || index >= f.symbols.length) return;
    const selected = (f.stay >= 0 && f.stay < f.symbols.length) ? f.symbols[f.stay] : null;
    const removed = f.symbols[index];
    f.symbols.splice(index, 1);
    if (!f.symbols.length) {
      f.stay = -1;
      f.current = 0;
      persistFinance();
      syncFinanceControls();
      renderAll();
      return;
    }
    f.stay = (selected && selected !== removed) ? f.symbols.indexOf(selected) : -1;
    if (f.current >= f.symbols.length) f.current = 0;
    persistFinance();
    syncFinanceControls();
    renderAll();
  }

  function syncFinanceControls() {
    if (!$('simFinSymbolList')) return;
    renderSimFinSymbols();
    $('simFinCycle').value = state.finance.cycle_s;
    $('simFinRefresh').value = state.finance.refresh_min;
    $('simFinRowGap').value = state.finance.row_gap;
    buildSimFinStay();
    buildSimFinColors();
  }

  function onSimFinStayChange() {
    const sel = $('simFinStay');
    const label = (sel && sel.selectedIndex >= 0) ? sel.options[sel.selectedIndex].text.trim() : 'Symbol display';
    onFinanceInput(label + ': OK');
  }

  function onFinanceInput(okMsg) {
    const f = state.finance;
    f.stay = parseInt($('simFinStay').value, 10);
    if (!Number.isFinite(f.stay) || f.stay < 0 || f.stay >= f.symbols.length) f.stay = -1;
    f.cycle_s = clamp(parseInt($('simFinCycle').value, 10) || 8, 3, 60);
    f.refresh_min = clamp(parseInt($('simFinRefresh').value, 10) || 10, 1, 60);
    f.row_gap = clamp(parseInt($('simFinRowGap').value, 10) || 0, 0, 10);
    if (f.current >= f.symbols.length) f.current = 0;
    f.nextCycle = Date.now() + f.cycle_s * 1000;
    ensureFinanceQuotes();
    persistFinance();
    syncFinanceControls();
    renderAll();
    if (okMsg) toast(okMsg);
  }

  function onFinanceColorInput() {
    const c = state.finance.colors;
    for (const [k] of FIN_COLOR_DEFS) {
      const el = $('sim_fc_' + k);
      if (el) c[k] = hex565(el.value);
    }
    const auto = $('sim_fin_badge_auto');
    if (auto) c.badge_auto = auto.checked;
    persistFinance();
    renderAll();
  }

  function resetFinColors() {
    state.finance.colors = Object.assign({}, FIN_COLOR_DEFAULT);
    persistFinance();
    buildSimFinColors();
    renderAll();
  }

  function initSelectKeyboardNav() {
    document.addEventListener('keydown', ev => {
      if (ev.key !== 'ArrowUp' && ev.key !== 'ArrowDown') return;
      const el = ev.target;
      if (!(el instanceof HTMLSelectElement) || el.disabled || el.multiple) return;
      if (ev.altKey || ev.ctrlKey || ev.metaKey) return;
      const opts = Array.from(el.options).filter(o => !o.disabled);
      if (!opts.length) return;
      let i = opts.findIndex(o => o.value === el.value);
      if (i < 0) i = 0;
      else i += (ev.key === 'ArrowDown' ? 1 : -1);
      if (i < 0) i = opts.length - 1;
      if (i >= opts.length) i = 0;
      ev.preventDefault();
      ev.stopPropagation();
      el.value = opts[i].value;
      el.dispatchEvent(new Event('change', { bubbles: true }));
    });
  }

  function initTabsAndControls() {
    for (let h = 0; h < 24; h++) {
      const v = String(h).padStart(2, '0') + ':00';
      for (const id of ['nstart', 'nend']) {
        const o = document.createElement('option'); o.value = h; o.textContent = v;
        $(id).appendChild(o);
      }
    }
    fillSettingsControls();
    ['brt', 'nen', 'nstart', 'nend', 'nb2', 'tzm', 'tzo'].forEach(id => {
      const el = $(id);
      el.addEventListener('input', onTimeInput);
      el.addEventListener('change', onTimeInput);
    });
    ['ssid', 'pass', 'lat', 'lon', 'unit', 'refresh'].forEach(id => {
      const el = $(id);
      el.addEventListener('change', readSettingsFromInputs);
    });
    $('lat').addEventListener('change', () => { saveSettings(); renderAll(); });
    $('lon').addEventListener('change', () => { saveSettings(); renderAll(); });
    $('unit').addEventListener('change', () => { readSettingsFromInputs(); renderAll(); });
    $('refresh').addEventListener('change', readSettingsFromInputs);
    $('powerBtn').addEventListener('click', powerCycle);
    $('weatherSource').textContent = state.weatherSource;
    fillAppsControls();
    syncFinanceControls();
    initSelectKeyboardNav();
  }

  // Inline HTML handlers resolve against window.
  Object.assign(window, {
    showTab, showMode, showInfoSub, scanWifi, saveWifi, enterApMode, searchCity, fetchWeather, useSampleWeather,
    onTimeInput, applySimSettings, resetStyle, applyTheme, copyStyleJson, downloadStyle, loadStyleFile, uploadStyleToDevice,
    showPicked, simulateUpload, rebootDevice, onAppsInput, onFinanceInput, onFinanceColorInput, resetFinColors,
    fetchFinanceLive, addSimFinSymbol, removeSimFinSymbol, onSimFinStayChange, simToast: toast,
  });

  function init() {
    loadSaved();
    if (!state.weather) state.weather = sampleWeather();
    normalizeStyle(state.style);
    initTabsAndControls();
    buildStyleControls();
    buildThemeOptions();
    updateBanner();
    applySimTitle();
    populateSimFiles();
    window.addEventListener('hashchange', syncSimLocation);
    syncSimLocation();
    renderAll();
    setInterval(() => renderAll(), 1000);
    // Try live fetches on startup; keep sample data when offline.
    fetchWeather();
    fetchFinanceLive();
  }

  init();
})();
