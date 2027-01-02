/* Simulator Preview tab logic: records the simulated 240x240 display canvas. */
(() => {
'use strict';
const $ = id => document.getElementById(id);

const PV_W = 240, PV_H = 240, PV_COUNT = PV_W * PV_H;
const PV_DB_NAME = 'smalltv-preview-db';
const PV_STORE = 'frames';
const PV_INTERVAL_KEY = 'smalltv-preview-interval';
const PV_MAX_KEY = 'smalltv-preview-max';
const PV_MIN_INTERVAL = 5000;
const PV_MAX_INTERVAL = 3600000;
const PV_DEFAULT_INTERVAL = 20000;
const PV_DEFAULT_MAX = 20;
const PV_MAX_FRAMES_LIMIT = 200;

let pvInit = false, pvActive = false, pvRecording = false, pvBusy = false, pvPaused = false;
let pvTimer = null, pvInterval = PV_DEFAULT_INTERVAL, pvMax = PV_DEFAULT_MAX, pvCanvas = null, pvCtx = null;
let pvDbPromise = null, pvStorageOk = true, pvHashes = new Set(), pvFrames = [], pvSeq = 1;
let pvLastRefresh = null, pvLastHash = null;

const PV_CRC_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320 ^ (c >>> 1)) : (c >>> 1);
    t[n] = c >>> 0;
  }
  return t;
})();

function pvOpenDb() {
  if (pvDbPromise) return pvDbPromise;
  pvDbPromise = new Promise((resolve, reject) => {
    if (!('indexedDB' in window)) { reject(new Error('IndexedDB unavailable')); return; }
    const req = indexedDB.open(PV_DB_NAME, 1);
    req.onupgradeneeded = () => {
      const db = req.result;
      if (!db.objectStoreNames.contains(PV_STORE)) db.createObjectStore(PV_STORE, { keyPath: 'hash' });
    };
    req.onsuccess = () => resolve(req.result);
    req.onerror = () => reject(req.error || new Error('IndexedDB error'));
  });
  return pvDbPromise;
}

async function pvTx(mode, fn) {
  const db = await pvOpenDb();
  return new Promise((resolve, reject) => {
    const tx = db.transaction(PV_STORE, mode);
    const req = fn(tx.objectStore(PV_STORE));
    tx.oncomplete = () => resolve(req && req.result);
    tx.onerror = () => reject(tx.error || new Error('IndexedDB error'));
    tx.onabort = () => reject(tx.error || new Error('IndexedDB aborted'));
  });
}

async function pvLoadIndex() {
  try {
    const all = await pvTx('readonly', store => store.getAll());
    pvFrames = (all || []).sort((a, b) => (a.seq || 0) - (b.seq || 0));
    pvHashes = new Set(pvFrames.map(f => f.hash));
    pvSeq = pvFrames.reduce((m, f) => Math.max(m, f.seq || 0), 0) + 1;
  } catch (e) {
    pvStorageOk = false;
    pvFrames = [];
    pvHashes = new Set();
  }
}

async function pvClearDatabase() {
  if (pvStorageOk) {
    try { await pvTx('readwrite', store => store.clear()); } catch (e) { /* ignore */ }
  }
  pvFrames = [];
  pvHashes = new Set();
  pvSeq = 1;
}

async function pvStoreFrame(hash, blob) {
  if (!pvStorageOk || pvHashes.has(hash)) return false;
  const rec = { hash, seq: pvSeq++, ts: Date.now(), blob };
  await pvTx('readwrite', store => store.put(rec));
  pvHashes.add(hash);
  pvFrames.push(rec);
  return true;
}

function pvToast(msg) {
  if (typeof window.simToast === 'function') window.simToast(msg);
}

function pvUpdateStatus(msg) {
  const el = $('previewStatus');
  if (!el) return;
  const parts = [];
  if (msg) parts.push(msg);
  parts.push('Stored: ' + pvFrames.length + ' / ' + pvMax);
  parts.push(pvRecording ? 'Recording' : 'Stopped');
  parts.push('Refresh: ' + pvInterval + ' ms');
  if (pvLastRefresh) parts.push('Updated: ' + pvLastRefresh.toLocaleTimeString());
  el.textContent = parts.join(' · ');
}

function pvStopRecording(msg) {
  if (!pvRecording) return;
  pvRecording = false;
  pvUpdateRecBtn();
  if (!pvActive) pvStopTimer();
  pvUpdateStatus(msg || 'Recording stopped');
  if (msg) pvToast(msg);
}

function pvUpdateRecBtn() {
  const b = $('previewRecBtn');
  if (!b) return;
  b.classList.toggle('recording', pvRecording);
  b.setAttribute('aria-pressed', pvRecording ? 'true' : 'false');
  b.title = pvRecording ? 'Stop recording' : 'Record unique images';
  b.setAttribute('aria-label', b.title);
}

function pvStopTimer() {
  if (pvTimer !== null) { clearTimeout(pvTimer); pvTimer = null; }
}

function pvSchedule(delay) {
  if (!pvInit || pvPaused) return;
  pvStopTimer();
  if (!(pvActive || pvRecording)) return;
  if (!$('previewCanvas')) return;
  pvTimer = setTimeout(pvTick, Math.max(0, delay === undefined ? pvInterval : delay));
}

function pvDecodePackbits(bytes) {
  const out = new Uint16Array(PV_COUNT);
  let p = 0, i = 0;
  while (i < bytes.length && p < PV_COUNT) {
    const t = bytes[i++];
    if (t & 0x80) {
      const n = (t & 0x7f) + 1;
      if (i + 1 >= bytes.length) throw new Error('truncated preview');
      const v = (bytes[i] << 8) | bytes[i + 1];
      i += 2;
      for (let k = 0; k < n && p < PV_COUNT; k++) out[p++] = v;
    } else {
      const n = t + 1;
      for (let k = 0; k < n && p < PV_COUNT; k++) {
        if (i + 1 >= bytes.length) throw new Error('truncated preview');
        out[p++] = (bytes[i] << 8) | bytes[i + 1];
        i += 2;
      }
    }
  }
  if (p !== PV_COUNT) throw new Error('incomplete preview');
  return out;
}

function pvHashPixels(px) {
  let h1 = 2166136261 >>> 0, h2 = 0x9e3779b9 >>> 0;
  for (let i = 0; i < px.length; i++) {
    const v = px[i], lo = v & 255, hi = v >> 8;
    h1 = Math.imul(h1 ^ lo, 16777619) >>> 0;
    h2 = Math.imul(h2 ^ hi, 2246822519) >>> 0;
    h1 = Math.imul(h1 ^ hi, 16777619) >>> 0;
    h2 = Math.imul(h2 ^ lo, 2246822519) >>> 0;
  }
  return h1.toString(16).padStart(8, '0') + h2.toString(16).padStart(8, '0');
}

function pvDrawPixels(px) {
  if (!pvCtx) return;
  const img = pvCtx.createImageData(PV_W, PV_H);
  const d = img.data;
  for (let i = 0; i < PV_COUNT; i++) {
    const v = px[i], r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
    const o = i * 4;
    d[o] = (r << 3) | (r >> 2);
    d[o + 1] = (g << 2) | (g >> 4);
    d[o + 2] = (b << 3) | (b >> 2);
    d[o + 3] = 255;
  }
  pvCtx.putImageData(img, 0, 0);
}

function pvCanvasBlob() {
  return new Promise(resolve => pvCanvas.toBlob(b => resolve(b), 'image/png'));
}

async function pvRefresh() {
  if (pvBusy) return;
  pvBusy = true;
  try {
    const srcCanvas = document.getElementById('screen');
    if (!srcCanvas) throw new Error('display canvas unavailable');
    const rgba = srcCanvas.getContext('2d').getImageData(0, 0, PV_W, PV_H).data;
    const px = new Uint16Array(PV_COUNT);
    for (let i = 0, j = 0; i < PV_COUNT; i++, j += 4) {
      px[i] = ((rgba[j] >> 3) << 11) | ((rgba[j + 1] >> 2) << 5) | (rgba[j + 2] >> 3);
    }
    const hash = pvHashPixels(px);
    const changed = hash !== pvLastHash;
    pvLastHash = hash;
    if (changed) pvDrawPixels(px);
    pvLastRefresh = new Date();
    let stopped = false;
    if (pvRecording && pvStorageOk && !pvHashes.has(hash)) {
      if (pvFrames.length >= pvMax) {
        pvStopRecording('Maximum previews reached');
        stopped = true;
      } else {
        const blob = await pvCanvasBlob();
        if (blob && !pvHashes.has(hash)) await pvStoreFrame(hash, blob);
        if (pvFrames.length >= pvMax) {
          pvStopRecording('Maximum previews reached');
          stopped = true;
        }
      }
    }
    if (!stopped) pvUpdateStatus(changed ? undefined : 'Unchanged');
  } catch (e) {
    pvUpdateStatus('Preview failed: ' + (e && e.message ? e.message : e));
  } finally {
    pvBusy = false;
  }
}
async function pvTick() {
  pvTimer = null;
  if (!(pvActive || pvRecording) || pvPaused) return;
  if (pvBusy) { pvSchedule(pvInterval); return; }
  const started = performance.now();
  await pvRefresh();
  if (pvActive || pvRecording) {
    const wait = Math.max(0, pvInterval - (performance.now() - started));
    pvSchedule(wait);
  }
}

function previewSetActive(active) {
  pvActive = !!active;
  if (!pvInit && pvActive) previewInit();
  if (!pvInit) return;
  if (pvActive || pvRecording) {
    if (!pvBusy) pvSchedule(0);
  } else {
    pvStopTimer();
  }
}

function previewInit() {
  if (pvInit) return;
  pvCanvas = $('previewCanvas');
  if (!pvCanvas) return;
  pvInit = true;
  pvCtx = pvCanvas.getContext('2d');
  const inp = $('previewInterval');
  if (inp) {
    let saved = PV_DEFAULT_INTERVAL;
    try { saved = parseInt(localStorage.getItem(PV_INTERVAL_KEY) || String(PV_DEFAULT_INTERVAL), 10); } catch (e) { /* ignore */ }
    if (!Number.isFinite(saved)) saved = PV_DEFAULT_INTERVAL;
    pvInterval = Math.max(PV_MIN_INTERVAL, Math.min(PV_MAX_INTERVAL, saved));
    inp.value = pvInterval;
    inp.addEventListener('change', () => pvSetInterval(inp.value));
  }
  const maxInp = $('previewMax');
  if (maxInp) {
    let savedMax = PV_DEFAULT_MAX;
    try { savedMax = parseInt(localStorage.getItem(PV_MAX_KEY) || String(PV_DEFAULT_MAX), 10); } catch (e) { /* ignore */ }
    if (!Number.isFinite(savedMax)) savedMax = PV_DEFAULT_MAX;
    pvMax = Math.max(1, Math.min(PV_MAX_FRAMES_LIMIT, savedMax));
    maxInp.value = pvMax;
    maxInp.addEventListener('change', () => pvSetMax(maxInp.value));
  }
  pvUpdateRecBtn();
  pvUpdateStatus('Loading preview…');
  pvLoadIndex().then(() => {
    pvUpdateStatus();
    if (pvActive || pvRecording) pvSchedule(0);
  });
}

function pvSetInterval(v) {
  let n = parseInt(v, 10);
  if (!Number.isFinite(n)) return;
  n = Math.max(PV_MIN_INTERVAL, Math.min(PV_MAX_INTERVAL, n));
  pvInterval = n;
  if ($('previewInterval')) $('previewInterval').value = n;
  try { localStorage.setItem(PV_INTERVAL_KEY, String(n)); } catch (e) { /* ignore */ }
  pvUpdateStatus();
  if (pvActive || pvRecording) pvSchedule(pvInterval);
}

function pvSetMax(v) {
  let n = parseInt(v, 10);
  if (!Number.isFinite(n)) return;
  n = Math.max(1, Math.min(PV_MAX_FRAMES_LIMIT, n));
  pvMax = n;
  if ($('previewMax')) $('previewMax').value = n;
  try { localStorage.setItem(PV_MAX_KEY, String(n)); } catch (e) { /* ignore */ }
  pvUpdateStatus();
}

function previewToggleRecord() {
  if (!pvInit) previewInit();
  if (pvRecording) {
    pvStopRecording('Recording stopped');
  } else {
    if (pvFrames.length >= pvMax) {
      pvToast('Maximum previews stored; download or clear first');
      return;
    }
    pvRecording = true;
    pvUpdateRecBtn();
    pvUpdateStatus('Recording');
    if (!pvBusy) pvSchedule(0);
    pvToast('Recording started');
  }
}

async function pvWaitIdle() {
  for (let i = 0; i < 200 && pvBusy; i++) await new Promise(r => setTimeout(r, 50));
}

async function previewClear() {
  pvPaused = true;
  pvStopTimer();
  await pvWaitIdle();
  try {
    await pvClearDatabase();
    pvUpdateStatus('Previews cleared');
    pvToast('Previews cleared');
  } catch (e) {
    pvUpdateStatus('Clear failed');
    pvToast('Clear failed');
  }
  pvPaused = false;
  if (pvActive || pvRecording) pvSchedule(0);
}

function pvCrc32(u8) {
  let c = 0xFFFFFFFF;
  for (let i = 0; i < u8.length; i++) c = PV_CRC_TABLE[(c ^ u8[i]) & 255] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}
function pvU16(arr, v) { arr.push(v & 255, (v >> 8) & 255); }
function pvU32(arr, v) { arr.push(v & 255, (v >> 8) & 255, (v >> 16) & 255, (v >>> 24) & 255); }

function pvFrameName(rec, used) {
  const d = new Date(rec && rec.ts ? rec.ts : Date.now());
  const pad = (n, w) => String(n).padStart(w || 2, '0');
  const base = 'preview-' + d.getFullYear() + '-' + pad(d.getMonth() + 1) + '-' + pad(d.getDate()) +
    '_' + pad(d.getHours()) + '-' + pad(d.getMinutes()) + '-' + pad(d.getSeconds()) + '-' +
    pad(d.getMilliseconds(), 3);
  let name = base + '.png';
  if (used) {
    let n = 2;
    while (used.has(name)) name = base + '-' + n++ + '.png';
    used.add(name);
  }
  return name;
}

function pvLoadBitmap(blob) {
  if (typeof createImageBitmap === 'function') return createImageBitmap(blob);
  return new Promise((resolve, reject) => {
    const url = URL.createObjectURL(blob);
    const img = new Image();
    img.onload = () => { URL.revokeObjectURL(url); resolve(img); };
    img.onerror = () => { URL.revokeObjectURL(url); reject(new Error('image load failed')); };
    img.src = url;
  });
}

async function pvBuildOverview(frames) {
  if (!frames || !frames.length) return null;
  const cols = Math.ceil(Math.sqrt(frames.length));
  const rows = Math.ceil(frames.length / cols);
  const canvas = document.createElement('canvas');
  canvas.width = cols * PV_W;
  canvas.height = rows * PV_H;
  const ctx = canvas.getContext('2d');
  ctx.imageSmoothingEnabled = false;
  for (let i = 0; i < frames.length; i++) {
    const bmp = await pvLoadBitmap(frames[i].blob);
    ctx.drawImage(bmp, (i % cols) * PV_W, Math.floor(i / cols) * PV_H);
    if (bmp && typeof bmp.close === 'function') bmp.close();
  }
  return new Promise(resolve => canvas.toBlob(b => resolve(b), 'image/png'));
}

async function pvBuildZip(entries) {
  const now = new Date();
  const dtime = ((now.getHours() & 31) << 11) | ((now.getMinutes() & 63) << 5) | ((now.getSeconds() >> 1) & 31);
  const ddate = (((now.getFullYear() - 1980) & 127) << 9) | (((now.getMonth() + 1) & 15) << 5) | (now.getDate() & 31);
  const enc = new TextEncoder();
  const parts = [], centrals = [];
  let offset = 0;
  for (const e of entries) {
    const name = enc.encode(e.name), crc = pvCrc32(e.data), size = e.data.length;
    const lh = [];
    pvU32(lh, 0x04034b50); pvU16(lh, 20); pvU16(lh, 0); pvU16(lh, 0);
    pvU16(lh, dtime); pvU16(lh, ddate); pvU32(lh, crc); pvU32(lh, size); pvU32(lh, size);
    pvU16(lh, name.length); pvU16(lh, 0);
    parts.push(new Uint8Array(lh), name, e.data);
    const ch = [];
    pvU32(ch, 0x02014b50); pvU16(ch, 20); pvU16(ch, 20); pvU16(ch, 0); pvU16(ch, 0);
    pvU16(ch, dtime); pvU16(ch, ddate); pvU32(ch, crc); pvU32(ch, size); pvU32(ch, size);
    pvU16(ch, name.length); pvU16(ch, 0); pvU16(ch, 0); pvU16(ch, 0); pvU16(ch, 0);
    pvU32(ch, 0); pvU32(ch, offset);
    centrals.push(new Uint8Array(ch), name);
    offset += lh.length + name.length + size;
  }
  const cdSize = centrals.reduce((n, a) => n + a.length, 0);
  const eocd = [];
  pvU32(eocd, 0x06054b50); pvU16(eocd, 0); pvU16(eocd, 0);
  pvU16(eocd, entries.length); pvU16(eocd, entries.length);
  pvU32(eocd, cdSize); pvU32(eocd, offset); pvU16(eocd, 0);
  return new Blob([...parts, ...centrals, new Uint8Array(eocd)], { type: 'application/zip' });
}

async function previewDownloadZip() {
  pvStopRecording(null);
  pvPaused = true;
  pvStopTimer();
  await pvWaitIdle();
  try {
    const sorted = pvFrames.slice().sort((a, b) => (a.seq || 0) - (b.seq || 0));
    if (!sorted.length) { pvToast('No previews to download'); return; }
    pvUpdateStatus('Preparing download…');
    const entries = [];
    const usedNames = new Set();
    for (let i = 0; i < sorted.length; i++) {
      const data = new Uint8Array(await sorted[i].blob.arrayBuffer());
      entries.push({ name: pvFrameName(sorted[i], usedNames), data });
    }
    const overview = await pvBuildOverview(sorted);
    if (overview) entries.push({ name: 'overview.png', data: new Uint8Array(await overview.arrayBuffer()) });
    const zip = await pvBuildZip(entries);
    const url = URL.createObjectURL(zip);
    const a = document.createElement('a');
    const ts = new Date().toISOString().replace(/[:.]/g, '-').slice(0, 19);
    a.href = url;
    a.download = 'smalltv-previews-' + ts + '.zip';
    document.body.appendChild(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(url), 5000);
    await pvClearDatabase();
    pvUpdateStatus('Previews downloaded');
    pvToast('Previews downloaded');
  } catch (e) {
    pvUpdateStatus('Download failed');
    pvToast('Download failed: ' + (e && e.message ? e.message : e));
  } finally {
    pvPaused = false;
    if (pvActive || pvRecording) pvSchedule(0);
  }
}

window.previewSetActive = previewSetActive;
window.previewInit = previewInit;
window.previewToggleRecord = previewToggleRecord;
window.previewDownloadZip = previewDownloadZip;
window.previewClear = previewClear;
})();
