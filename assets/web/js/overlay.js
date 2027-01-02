/* Movable, resizable, closable overlay windows. */
(function (global) {
  'use strict';
  let layer = null;
  let zTop = 1000;
  const clamp = (v, a, b) => (v < a ? a : v > b ? b : v);

  function ensureLayer() {
    if (!layer) {
      layer = document.createElement('div');
      layer.id = 'winLayer';
      layer.className = 'winlayer';
      document.body.appendChild(layer);
    }
    return layer;
  }

  function open(opts) {
    opts = opts || {};
    ensureLayer();
    const win = document.createElement('div');
    win.className = 'win';
    const bar = document.createElement('div');
    bar.className = 'win-title';
    const title = document.createElement('span');
    title.className = 'win-title-text';
    title.textContent = opts.title || '';
    const close = document.createElement('button');
    close.type = 'button';
    close.className = 'win-close';
    close.title = 'Close';
    close.innerHTML = '&times;';
    const body = document.createElement('div');
    body.className = 'win-body';
    const grip = document.createElement('div');
    grip.className = 'win-resize';
    grip.title = 'Resize';
    bar.append(title, close);
    win.append(bar, body, grip);
    layer.appendChild(win);

    const vw = () => window.innerWidth;
    const vh = () => window.innerHeight;
    let w = Math.min(opts.width || 760, Math.max(260, vw() - 16));
    let h = Math.min(opts.height || 540, Math.max(160, vh() - 16));
    let x = opts.left !== undefined ? opts.left : Math.max(8, Math.round((vw() - w) / 2));
    let y = opts.top !== undefined ? opts.top : Math.max(8, Math.round((vh() - h) / 2));
    x = clamp(x, 0, Math.max(0, vw() - w));
    y = clamp(y, 0, Math.max(0, vh() - h));
    win.style.width = w + 'px';
    win.style.height = h + 'px';
    win.style.left = x + 'px';
    win.style.top = y + 'px';

    function bringFront() { win.style.zIndex = String(++zTop); }
    win.addEventListener('pointerdown', bringFront);
    bringFront();

    close.addEventListener('click', ev => {
      ev.stopPropagation();
      win.remove();
      if (opts.onClose) opts.onClose();
    });

    bar.addEventListener('pointerdown', ev => {
      if (ev.button !== 0 || ev.target.closest('.win-close')) return;
      ev.preventDefault();
      bringFront();
      const sx = ev.clientX, sy = ev.clientY;
      const ox = parseFloat(win.style.left) || 0, oy = parseFloat(win.style.top) || 0;
      const cw = win.offsetWidth, ch = win.offsetHeight;
      const move = e2 => {
        const nx = clamp(ox + e2.clientX - sx, 0, Math.max(0, vw() - Math.min(cw, vw())));
        const ny = clamp(oy + e2.clientY - sy, 0, Math.max(0, vh() - Math.min(ch, vh())));
        win.style.left = nx + 'px';
        win.style.top = ny + 'px';
      };
      const up = () => {
        window.removeEventListener('pointermove', move);
        window.removeEventListener('pointerup', up);
      };
      window.addEventListener('pointermove', move);
      window.addEventListener('pointerup', up);
    });

    grip.addEventListener('pointerdown', ev => {
      if (ev.button !== 0) return;
      ev.preventDefault();
      ev.stopPropagation();
      bringFront();
      const sx = ev.clientX, sy = ev.clientY;
      const ow = win.offsetWidth, oh = win.offsetHeight;
      const ox = parseFloat(win.style.left) || 0, oy = parseFloat(win.style.top) || 0;
      const move = e2 => {
        const maxW = Math.max(260, vw() - ox - 4);
        const maxH = Math.max(160, vh() - oy - 4);
        win.style.width = clamp(ow + e2.clientX - sx, 260, maxW) + 'px';
        win.style.height = clamp(oh + e2.clientY - sy, 160, maxH) + 'px';
      };
      const up = () => {
        window.removeEventListener('pointermove', move);
        window.removeEventListener('pointerup', up);
      };
      window.addEventListener('pointermove', move);
      window.addEventListener('pointerup', up);
    });

    function fitHeight() {
      const cs = window.getComputedStyle(body);
      const pad = (parseFloat(cs.paddingTop) || 0) + (parseFloat(cs.paddingBottom) || 0);
      const child = body.firstElementChild;
      const content = child ? child.getBoundingClientRect().height : body.scrollHeight;
      const titleH = bar.getBoundingClientRect().height;
      const maxH = Math.max(120, vh() - 16);
      // Leave a small tolerance for border/subpixel rounding and collapsed
      // child margins so auto-sized help overlays do not show a scrollbar.
      const target = clamp(Math.ceil(titleH + content + pad) + 12, 120, maxH);
      win.style.height = target + 'px';
      const top = parseFloat(win.style.top) || 0;
      win.style.top = clamp(top, 0, Math.max(0, vh() - target)) + 'px';
      return target;
    }

    return {
      el: win,
      body,
      titleEl: title,
      setTitle(text) { title.textContent = text; },
      fitHeight,
      close() { win.remove(); },
      isOpen() { return win.isConnected; },
    };
  }

  global.Overlay = { open };
})(window);
