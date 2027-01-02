/* Help content shown in a floating overlay window. */
(function (global) {
  'use strict';

  const SECTIONS = [
    {
      title: 'Core modes and apps',
      html: '<p>The configuration page has three modes: <b>Core</b>, <b>Weather</b> and <b>Finance</b>. Each mode shows only its own tabs. Core contains General, Preview, Network, Files, Firmware and Info; Weather contains Style and Data; Finance contains Source and Style.</p>' +
        '<p>The Core <b>General</b> tab chooses whether the display stays on one app or cycles between Weather and Finance at the configured interval. The Finance tab configures symbols, symbol cycling/refresh intervals and whether to stay on a specific symbol.</p>',
    },
    {
      title: 'Network / Wi-Fi',
      html: '<p>Saving Wi-Fi writes <code>/alt.json</code> and restarts the device. The stock <code>/config.json</code> is imported first on boot and then overridden by <code>/alt.json</code>.</p>' +
        '<p>In AP setup mode, join the open network <code>SmallTV-ALT-…</code> and open <code>http://192.168.4.1/</code>.</p>',
    },
    {
      title: 'Weather',
      html: '<p>Weather comes from Open-Meteo over plain HTTP (no API key). City search and latitude/longitude on <b>Core → General</b> set the display location.</p>' +
        '<p>The <b>Weather → Data</b> tab selects temperature units (°C/°F) and the refresh interval that controls how often the current condition and the three forecast days are fetched.</p>',
    },
    {
      title: 'Finance',
      html: '<p>The Finance → <b>Source</b> tab configures the optional finance app and the active display app. Add crypto or US stock symbols (up to 8) with the list editor. Crypto plain symbols such as <code>BTC</code> become <code>BTCUSDT</code>; full pairs like <code>ETHUSDT</code> also work. Stock tickers such as <code>AAPL</code>, <code>NVDA</code>, <code>MSFT</code> are detected automatically; common names like Apple, Nvidia and Microsoft are mapped to tickers. The display shows price, percentage/absolute change and a trend chart (24 h hourly for crypto, 24-day daily for stocks).</p>' +
        '<p>The Finance → <b>Style</b> tab configures colors for every component (background, quotes and chart panel backgrounds, border, badge, text, price, up/down change and chart, muted, grid, range label); they are stored under <code>colors</code> in <code>/config/finance/config.json</code>. Selectors and color changes apply immediately. Symbol cycling uses partial redraws so the screen no longer flashes. Web assets are loaded from <code>/apps/finance/</code>. Crypto data comes from the plain-HTTP Binance endpoint <code>data-api.binance.vision</code>; US stocks use Tencent plain-HTTP quote and daily kline endpoints (<code>qt.gtimg.cn</code>, <code>proxy.finance.qq.com</code>).</p>',
    },
    {
      title: 'Time & display',
      html: '<p>Time is synchronised from NTP, falling back to the weather server HTTP <code>Date</code> header when NTP is blocked. The NTP interval adapts from 5 minutes up to 1280 minutes: it grows while drift stays below 50 ms, holds in the 50–100 ms band, and shortens if drift exceeds 100 ms. A small software skew correction (shown in the Firmware tab) keeps the clock aligned between syncs. A manual UTC offset overrides the API timezone offset.</p>' +
        '<p>Night dimming uses local time and switches between the main brightness and the configured night brightness.</p>',
    },
    {
      title: 'Info',
      html: '<p>The <b>Info</b> tab uses sub-tabs for <b>Device</b>, <b>NTP time sync</b> and <b>Weather service</b>. Device shows IP address, Wi-Fi RSSI, free heap, current time, firmware version and uptime; NTP shows the adaptive sync interval, drift, skew correction and sync count; Weather service shows last query, duration, HTTP result, endpoint, parameters, timeouts and data age.</p>' +
        '<p>The General, Preview, Style, Data and Info tabs are loaded on demand from LittleFS (<code>/apps/common/tabs/</code> and <code>/apps/weather/tabs/</code>), keeping the initial page small.</p>',
    },
    {
      title: 'Style',
      html: '<p>Themes are baked-in style files selected by their file basename. Fonts are read from LittleFS: stock <code>Alibaba20.vlw</code> / <code>apps.vlw</code> and the custom fonts under <code>/apps/common/fonts/</code>, and style/config data under <code>/config/weather/</code>.</p>' +
        '<p>Weight is normal or synthetic bold; sizes are cap heights in pixels. The date/weekday line auto-scales to fill the width while preserving the Date / Date Weekday size ratio; Weekday size also controls the forecast/NOW labels.</p>',
    },
    {
      title: 'Files & viewers',
      html: '<ul>' +
        '<li><b>View</b> opens any file in a movable, resizable, closable overlay. Text/JSON is formatted, images are previewed, <code>.vlw</code> fonts show a glyph grid, and <code>alt_icons.bin</code> shows the weather icon pack.</li>' +
        '<li><b>.gz</b> files are gzip-compressed; the viewer and web server decompress them on the fly. Web UI artifacts are hosted in LittleFS under <code>/apps/common/</code> and <code>/apps/weather/</code> (<code>index.html.gz</code>, <code>css/app.css.gz</code>, <code>js/*.js.gz</code>, <code>tabs/*.html.gz</code>).</li>' +
        '<li>Uploading a <code>.tar</code> extracts it into the current folder; folder <b>Download</b> creates <code>&lt;folder&gt;.tar</code>.</li>' +
        '<li><b>Download FS archive</b> streams the whole LittleFS as a tar. <b>Replace entire FS</b> replaces all LittleFS contents from an uploaded <code>.tar</code> or <code>.tgz</code> (the browser decompresses <code>.tgz</code> first; the device validates the stream). Keep a backup archive before replacing.</li>' +
        '<li>Files marked with a lock are protected runtime/settings/font files and cannot be overwritten, moved or deleted.</li>' +
        '<li><b>Enable app logging</b> toggles persistent diagnostics in <code>/var/app.log</code> (off by default). The log records upstream HTTP failures and low-heap/heap telemetry with timestamps; when it exceeds 50 KiB it rotates to <code>/var/app-old.log</code>.</li>' +
        '</ul>',
    },
    {
      title: 'Firmware & recovery',
      html: '<p>The Upload accepts a combined eboot+app <code>.bin</code> and validates the image headers and available staging space. The Firmware tab shows the running image size and the maximum next image size.</p>' +
        '<p>If the hosted web UI files are missing, the firmware embeds a compact recovery page with the Upload and full-FS restore. Three short power cycles within a minute force AP setup mode.</p>',
    },
  ];

  const TOPICS = {
    general: {
      title: 'General help',
      html: '<p><b>App mode</b> chooses how the display chooses between the two apps:</p>' +
        '<ul>' +
        '<li><b>Stay on one app</b> keeps the selected <b>Display app</b> on screen.</li>' +
        '<li><b>Cycle between apps</b> rotates Weather → Finance → Weather every <b>Cycle every</b> seconds.</li>' +
        '</ul>' +
        '<p>App changes are applied immediately when a selector is changed. All dropdown selectors can be navigated with the keyboard: focus one and press ArrowUp / ArrowDown to choose and apply the previous/next entry. App switching uses partial redraws to avoid screen flashes.</p>' +
        '<p>Brightness changes apply immediately while dragging. Night dimming switches between the main brightness and the configured night brightness using local time; a manual UTC offset overrides the API timezone offset.</p>' +
        '<p>Time is synchronised from NTP, falling back to the weather server HTTP <code>Date</code> header when NTP is blocked. The NTP interval adapts from 5 minutes up to 1280 minutes based on measured drift, with a small software skew correction between syncs.</p>',
    },
    preview: {
      title: 'Preview help',
      html: '<p>The Preview tab shows the current 240×240 device display bitmap served by <code>/api/preview</code>. The refresh interval defaults to 20000 ms with a 5000 ms minimum; the setting is stored in the browser. A screen-change version is sent with each request, so unchanged polls return HTTP 304 without rendering or transferring a bitmap.</p>' +
        '<p>The filled-circle button records every unique image into browser storage (IndexedDB), up to the configurable <b>Max</b> count (default 20). While recording it becomes a filled square. Recording stops when the square is pressed, when the maximum is reached, or when <b>Download Previews</b> is pressed — switching tabs or blurring the page does not stop it.</p>' +
        '<p><b>Download Previews</b> packages all collected PNG frames as a zip file (named by capture timestamp) plus a single <code>overview.png</code> grid laid out as square as possible, and clears them afterwards. <b>Clear Previews</b> clears the collected frames manually.</p>',
    },
    finance: {
      title: 'Finance help',
      html: '<p>Add a comma-separated list of up to 8 crypto or US stock symbols.</p>' +
        '<ul>' +
        '<li><b>Crypto:</b> plain symbols get <code>USDT</code> appended (<code>BTC</code> → <code>BTCUSDT</code>); full pairs like <code>ETHUSDT</code> also work.</li>' +
        '<li><b>Stocks:</b> tickers such as <code>AAPL</code>, <code>NVDA</code>, <code>MSFT</code> are detected automatically and use US quotes with a 24-day daily trend chart. Common names are mapped: Apple→AAPL, Nvidia→NVDA, Microsoft→MSFT, Tesla→TSLA, Amazon→AMZN, Alphabet/Google→GOOGL, Meta→META.</li>' +
        '<li><b>Symbol display:</b> cycle through the list or stay on one selected symbol; <b>Cycle every</b> and <b>Refresh every</b> control timing.</li>' +
        '</ul>' +
        '<p>The Finance → <b>Style</b> tab contains the <b>Row gap</b> setting (fixed pixel spacing between header, price, percentage and absolute rows; the price font shrinks to fit width and lower rows scale proportionally) and all component colors, stored under <code>colors</code> in <code>/config/finance/config.json</code>. With <b>Auto per symbol</b> checked, the badge uses the per-symbol palette and automatic contrast text; uncheck it to use the configured Badge and Badge text colors.</p>' +
        '<p>Selectors and color pickers apply immediately; the Save button remains for explicit re-apply.</p>',
    },
  };

  const SECTION_FOR_TOPIC = { network: 1, weather: 2, time: 4, device: 5, style: 6, files: 7, firmware: 8 };
  let activeTopicWin = null, activeTopicKey = null;
  let activeHelpWin = null;

  function closeActiveTopic() {
    if (activeTopicWin) { activeTopicWin.close(); activeTopicWin = null; }
    activeTopicKey = null;
  }

  function openHelp() {
    if (activeHelpWin && activeHelpWin.isOpen()) {
      activeHelpWin.close();
      activeHelpWin = null;
      return;
    }
    closeActiveTopic();
    const width = Math.max(300, Math.round(window.innerWidth * 0.5));
    const height = Math.max(220, Math.min(560, Math.round(window.innerHeight * 0.6)));
    let win;
    win = global.Overlay.open({ title: 'Help', width, height, onClose: () => { if (activeHelpWin === win) activeHelpWin = null; } });
    activeHelpWin = win;
    const root = document.createElement('div');
    root.className = 'help';
    const intro = document.createElement('p');
    intro.className = 'help-intro';
    intro.textContent = 'SmallTV Ultra - Mutli-App firmware help. Drag the title bar to move, drag the lower-right corner to resize, and use × to close.';
    root.appendChild(intro);
    SECTIONS.forEach(section => {
      const h = document.createElement('h3');
      h.textContent = section.title;
      const body = document.createElement('div');
      body.innerHTML = section.html;
      root.append(h, body);
    });
    win.body.appendChild(root);
  }

  function openTopic(key) {
    const topic = TOPICS[key] ||
      (SECTION_FOR_TOPIC[key] !== undefined ? SECTIONS[SECTION_FOR_TOPIC[key]] : null);
    if (!topic) return;
    if (activeTopicWin && activeTopicWin.isOpen() && activeTopicKey === key) {
      closeActiveTopic();
      return;
    }
    closeActiveTopic();
    const width = Math.max(300, Math.round(window.innerWidth * 0.5));
    let win;
    win = global.Overlay.open({
      title: topic.title, width, height: 200,
      onClose: () => { if (activeTopicWin === win) { activeTopicWin = null; activeTopicKey = null; } },
    });
    activeTopicWin = win;
    activeTopicKey = key;
    const root = document.createElement('div');
    root.className = 'help help-topic';
    root.innerHTML = topic.html;
    win.body.appendChild(root);
    if (win.fitHeight) win.fitHeight();
  }

  global.Help = { open: openHelp, topic: openTopic };
})(window);
