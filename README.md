# SmallTV Ultra — Alternative Weather Clock Firmware

Replacement firmware for the **GeekMagic SmallTV Ultra** (ESP8266EX / ESP-12F, 4 MB flash,
ST7789V 240×240 TFT). It shows a large full-width clock/date box on top and a 2×2 grid
below with **NOW** plus the next three forecast days.

![UI preview](preview.png)

## Layout

Compared with the reference mock-up this build:

- scales the clock to fill the full horizontal space and auto-scales the date line to fill
  the width, using the extra date-line height taken from the forecast rows;
- shows **NOW + 3 forecast days** in the 2×2 grid; the NOW cell keeps today's high/low
  steady at the bottom-left, shows the current temperature at the top-right with the
  same 4 px padding, and centers the current condition icon in the remaining space;
- uses the **GeekMagic weather icons** (`n01d…n50d`, transparent 128×128 PNG sources in
  `assets/stock/icons/`, antialiased alpha + RGB565 run-length encoded into the LittleFS
  `/apps/weather/icons/alt_icons.bin` asset file), not replacement clip art.
  V9.0.55 ships a single day-icon set (no night variants); the firmware uses it, as does
  stock;
- has no outer border/perimeter; only single 1px internal grid lines separate the clock
  and the four cells below;
- shows each forecast's **low** temperature (blue) with the **high above it** (orange);
- digits use the configured style font with normalised digit heights/baselines;
  positive temperatures have no `+`; styles are configurable at runtime (see below);
- date format is `DDD YYYY-MM-DD`; the weekday+date line auto-fits the full width, keeping
  the configured Date / Date Weekday font and size ratio;
- uses the panel's BGR order (`TFT_RGB_ORDER=0`) and `setSwapBytes(true)` for
  `pushImage()` text glyphs so on-device colours match `preview.png`.

Geometry (240×240):

| Element | Position |
|---|---|
| Outer border | none (no rounded perimeter); internal grid lines are full-width/full-height |
| Top / forecast divider | 1px horizontal line below the clock, dynamically at `y = time_y + clock_size + 7` where `time_y = 8 + date_line_height + 7` (with parity adjustment to keep both forecast rows equal); the baked style fits the date line to 20 px and uses a 52 px clock, giving `time_y=35` and divider `y=94` |
| Date row (`DDD YYYY-MM-DD`) | `(8, 8)`, auto-scaled to fill the horizontal advance width (`x=8..232`) and centered within it using the configured Date / Date Weekday styles (independent font, size, weight and colour) and size ratio; with Digital7Mono, `MM-DD` after the first `-` is shifted left by 70% of a digit advance (clamped to avoid touching the dash); if its height changes at midnight the full layout redraws |
| Time (`HH:MM`, seconds) | `(8, time_y)`, configured clock font filling the full width up to `x=232` (baked digital style: 54 px Digital7Mono; coloured hour, colon+minutes, seconds); seconds bottom-aligned with the clock digits |
| Bottom margin | configurable in Style (`bottom_margin`, default `2` px, range `0–20`); the grid ends above it at `y = 239 − margin` (default `y=237`) |
| Forecast grid | below the divider to the grid bottom; 1px dividers at `x=120` and the midpoint of the grid area, adjusted so both rows have equal height (71 px each at the baked default style) |
| NOW cell (top-left) | label `NOW`, current weather icon (baked default 48 px, `cur_icon`) centered in the largest free rectangle (right of the left text column and below the current temperature), today high/low steady bottom-left, current temperature top-right with 4 px padding |
| Forecast cells | day label top-left, high/low temps bottom-left, forecast icon (baked default 50 px, `fc_icon`) centered in the remaining space |

## Hardware

| | |
|---|---|
| MCU | ESP8266EX, 80 KB DRAM, 4 MB flash |
| Display | ST7789V, 240×240, SPI: MOSI=GPIO13, SCK=GPIO14, DC=GPIO0, RST=GPIO2, CS=GND |
| Backlight | GPIO5, active low (PWM dimming) |
| Flash layout | eboot @ `0x0`, app @ `0x1000` (1 MB area), stock LittleFS @ `0x100000` (3 MB) |

The build keeps the flash layout identical to the factory firmware so the stock LittleFS
(fonts, icons, stock settings) stays intact and is never formatted.

## Features

- Compact weather clock UI as shown above; flicker-free partial redraws update only the
  changed time/date/NOW-temp glyph cells (seconds every second).
- Boot messages use the stock LittleFS `Alibaba20.vlw` font and the connected IP screen
  stays visible for 5 seconds.
- Weather from [Open-Meteo](https://open-meteo.com/) over plain HTTP (no API key):
  current condition + icon, plus today's high/low (shown as NOW) and the next three
  daily high/low forecasts. The web configuration server starts before the first weather
  request, weather retries back off exponentially after failures, and upstream HTTP waits
  opportunistically service web requests (with a short DNS/TCP timeout) so an upstream
  outage does not block the configuration pages/APIs.
- Time from NTP (`pool.ntp.org`, `time.google.com`, `time.cloudflare.com`); if NTP is
  blocked, the clock falls back to the weather server's HTTP `Date` header. The SNTP poll
  interval is adaptive: it starts at 5 minutes, doubles up to 1280 minutes while measured
  drift stays below 50 ms, holds in the 50–100 ms band for stability, and halves when drift
  exceeds 100 ms. The firmware estimates the oscillator skew and applies tiny software
  corrections between syncs so long intervals stay accurate; `/api/status` reports
  `sync_min`, `sync_drift_ms`, `sync_skew_ppm` and `syncs`.
- Optional **Finance** display app (selected from the web **Finance** tab): cycles through
  a configured list of crypto and US stock symbols (default `BTC`, `ETH`, `SOL`; crypto
  plain symbols get `USDT` appended, while stock tickers such as `AAPL`, `NVDA`, `MSFT`
  are detected automatically and common names like Apple/Nvidia/Microsoft are mapped to
  tickers), showing price, percentage/absolute change and a trend chart (24 h hourly for
  crypto, 24-day daily for stocks). Crypto data uses the plain-HTTP
  `data-api.binance.vision` endpoint; US stocks use Tencent plain-HTTP quote and daily
  kline endpoints (`qt.gtimg.cn`, `proxy.finance.qq.com`) to stay within the ESP8266
  heap/TLS budget. Settings live in `/config/finance/config.json` (including per-component
  `colors` for background, quotes/chart panel backgrounds, border, badge, text, price,
  up/down change/chart, muted, grid and range label, plus configurable `row_gap` px spaced between the four finance
  rows); the dynamic price font shrinks to respect both width and the fixed row gaps.
  The trend chart fills the lower card, with the range label overlaid transparently over
  the chart line and grid. Symbol changes use partial region redraws to avoid screen flicker.
  The active display app is stored as `app` in `/alt.json`.
- Reads the existing stock configuration on first boot: `config.json` (Wi-Fi),
  `lon.json` (latitude/longitude), `city.json` (city name / lookup fallback), `unit.json`
  (°C/°F), `brt.json` (brightness), `timebrt.json` (night dimming), `w_i.json` (weather
  interval). Its own overrides are saved to `/alt.json`.
- Web configuration page (dark theme, mobile friendly) with three modes: **Core**
  (General, Preview, Network, Files, Firmware, Info), **Weather** (Style, Data) and
  **Finance** (Source, Style). Hosted from LittleFS as gzip-compressed
  `.gz` artifacts in the multi-app tree:
  - `/apps/common/`: `index.html.gz`, `css/app.css.gz`,
    `js/{overlay,vlw-viewer,help,app,general-app,preview-app}.js.gz`,
    `tabs/{device,general,preview}.html.gz`
  - `/apps/weather/`: `js/{icon-viewer,style-app,data-app}.js.gz`,
    `tabs/{style,data}.html.gz`, `icons/alt_icons.bin`
  The firmware serves logical URLs (`/`, `/apps/common/...`, `/apps/weather/...`) with
  `Content-Encoding: gzip` and also maps legacy `/css/*`, `/js/*`, `/tabs/*`,
  `/index.html` paths to the new locations for compatibility. The file viewer gunzips
  `.gz` on the fly. General, Style, Data and Info are fetched only when their tab is
  opened, keeping the initial page small. The firmware
  embeds only a compact pure-HTML recovery fallback page (`assets/web/fallback.html`) used
  when `/apps/common/index.html.gz` and legacy `/index.html.gz` are missing or LittleFS is unavailable; it supports OTA upload,
  full-FS tar restore and reboot without JavaScript. Inline help text is hidden behind
  section `?` buttons that open a formatted, auto-sized overlay at 50% viewport width; the
  global `?` opens the full help overlay. All `<select>` controls support ArrowUp/ArrowDown
  to select and apply the previous/next entry.
  - General (first Core tab): single merged panel with brightness at the top (applied immediately), then app mode, display app and cycle interval (applied immediately; app switches use region/band redraws to avoid a blank-screen flash, `GET/POST /api/apps`), then time/display settings (night dimming window, manual UTC offset) and weather location (city search with Open-Meteo geocoding, direct lat/lon entry), applied together with one Apply button;
  - Preview: live exact 240×240 display bitmap from `GET /api/preview` (packbits RLE RGB565 stream), refreshed every 20000 ms by default with a 5000 ms minimum and a screen-change dirty version (`304` when unchanged); combined circle/square record button stores every unique frame as PNG in browser IndexedDB up to the configurable max (default 20), Download Previews builds and downloads a zip of timestamp-named PNG frames plus a square-grid `overview.png` then clears them, and Clear Previews clears them manually. Recording stops via the stop button, at the max count, or on Download Previews (not on blur);
  - Network: Wi-Fi SSID scan + password, save & restart, AP setup mode;
  - Finance: comma-separated crypto/stock symbol list (stock tickers or common names
    like Apple/Nvidia/Microsoft), symbol cycle or stay-on-one-symbol selection, cycle and
    refresh intervals, and per-component color configuration including background;
    selectors/color pickers apply immediately (`POST /api/finance`, `GET /api/finance`);
  - Weather / Data: temperature units (°C/°F) and weather refresh interval, with the Weather section `?` help;
  - Info: sub-tabs for Device, NTP time sync and Weather service, with IP, RSSI, free
    heap, local time, firmware version, uptime, adaptive NTP interval/drift/skew/sync
    count, and weather-service query time, duration, HTTP result, endpoint, parameters,
    timeouts, refresh
    interval, data age and request/failure counts (from `/api/status`);
  - Style: table layout with Element / Font / Size / Weight / Color / Accent columns for
    clock hour, seconds, date, date weekday, weekday, high, low and current temp, plus
    current/forecast icon sizes, bottom margin (default 2 px), grid line colour and
    background. Date and Date Weekday sizes set the ratio of the auto-fitted date line;
    Weekday sizes the forecast/NOW cell labels;
  - Files: browse the LittleFS, show per-file sizes and total used/free space, toggle
    persistent app logging (`/var/app.log`, off by default; rotates at 50 KiB to
    `/var/app-old.log`), and **View** any file in a movable, resizable, closable overlay (`/apps/common/js/overlay.js`).
    Text/JSON is formatted, images are previewed, `.vlw` fonts render as a glyph grid
    (`/apps/common/js/vlw-viewer.js` parses the VLW v11 header/glyph table/alpha bitmaps), and
    `alt_icons.bin` renders the AIC1 weather-icon gallery (`/apps/weather/js/icon-viewer.js`).
    `.gz` files are gzip-decompressed in the browser before display, so compressed text,
    VLW or icon files can be inspected directly. Empty/unknown binaries fall back to a
    hex view. Download files, upload files (with overwrite confirmation), upload a `.tar`
    archive to extract
    its files/folders into the current folder (protected targets are skipped), create
    folders, rename/move entries, delete files/folders (recursively), download a folder
    as `<folder>.tar` (`GET /api/files/archive?path=/folder`), download the whole
    filesystem as a streaming `littlefs.tar` archive (`GET /api/files/archive`, also a
    toolbar button), and **Replace entire FS** from an uploaded `.tar` or `.tgz`/`.tar.gz`
    archive (`POST /api/files/restore?confirm=replace`). The restore endpoint streams and
    validates a standard tar archive directly into LittleFS (clearing the filesystem on
    the first valid entry), so no full-archive RAM buffer is needed. `.tgz`/`.tar.gz` is
    decompressed in the browser before upload because a 32 KB gzip window does not fit in
    ESP8266 heap; the bootloader (eboot) and app are never touched. After a successful
    restore `config.json`/`alt.json`/`style.json` are reloaded; reboot to apply restored
    Wi-Fi settings. A failed/aborted restore may leave a partial filesystem, so keep a
    downloaded FS archive before replacing.
    Runtime/settings/font files are protected from overwrite, move and delete:
    `alt.json`, `alt_boot`, `city.json`, `config.json`, `lon.json`, `style.json`,
    optional stock config files (`unit.json`, `brt.json`, `timebrt.json`, `w_i.json`),
    the active stock fonts (`Alibaba20.vlw`, `apps.vlw`), and
    everything under `/fonts` and `/icons`; attempting to modify them returns HTTP 403.
    Unused stock web/album/media assets remain manageable so they can be deleted. Missing protected files (such as the
    offload fonts/icons on a fresh install) can be uploaded once; existing offload asset
    files can be updated with confirmation, while stock critical files stay locked.
    API: `GET /api/files?path=/`, `GET /api/file?path=...`,
    `GET /api/files/archive`, `POST /api/files/upload?path=...`,
    `POST /api/files/restore?confirm=replace`, and `POST /api/files` with
    `op=mkdir|rename|delete`;
  - Firmware: OTA upload with current image size and maximum next OTA image size shown
    (from `/api/status` `fw_size`/`fw_max`, computed from `ESP.getSketchSize()` and the
    free 1 MB app area), reboot. File inputs use custom-styled Choose-file pickers.
- Runtime style rendering: all UI fonts are read from the LittleFS `.vlw` files on
  demand (glyph metrics + bitmap scaling in RAM, no full font loaded). Besides the stock
  `Alibaba20` and `apps` fonts, five offloaded fonts —
  `AutomateRegular`, `AutomateLight`, `AutomataRegular`, `AutomataLight` and
  `Digital7Mono` — are generated as standard `.vlw` files from the WOFF2/OTF/TTF sources
  in `assets/stock/fonts/` and live in the LittleFS `/apps/common/fonts/` directory (legacy `/fonts/` and root paths are still read as fallbacks); the firmware no
  longer embeds them. The Automata trial subset lacks `:`, `-` and `°`; a two-round-dot `:` is generated
  at build time, while `-` and `°` fall back to `Alibaba20`. Digital7Mono lacks `°`, so it
  also falls back to `Alibaba20`. If a font file is missing, UI text falls back to
  `Alibaba20.vlw`; missing weather icons simply draw nothing until
  `/apps/weather/icons/alt_icons.bin` is installed. Current temp uses the same style attributes as the other temp entries;
  current/forecast icon sizes are separate fields. Missing glyphs fall back to
  `Alibaba20`; bold is synthetic (1 px offset). Style is persisted to `/config/weather/style.json` (legacy `/style.json` is migrated automatically on boot).
- Baked-in themes: style JSON files live in [`assets/themes/`](assets/themes). The
  PlatformIO pre-build script [`scripts/embed_style.py`](scripts/embed_style.py) compiles
  every `*.json` into `src/assets/themes.h`; the firmware defaults to the first theme
  (sorted by basename) and the Style tab lets you select them by file basename
  (`default-style`, `default-style-2`, …) via **Apply Theme** or
  `POST /api/theme?name=<basename>`. There is no theme creation/deletion/management;
  theme files are baked into the image. Runtime `/config/weather/style.json` (saved from the web UI or
  uploaded over `/api/style/upload`) overlays the baked-in baseline; manual style edits
  clear the selected theme name. Use **Style → Reset defaults** (or
  `GET /api/style/defaults`) to reload the default theme values without reflashing. The
  JSON schema matches `/api/style`: `f` font id
  (`5 = Alibaba20`, `6 = apps`, `7 = AutomateRegular`, `8 = AutomateLight`,
  `9 = AutomataRegular`, `10 = AutomataLight`, `11 = Digital7Mono`; unsupported
  legacy IDs are remapped to `Alibaba20` on load), `s` cap height px,
  `w` weight (`0`/`1`), `c` RGB565 colour; `accent`,
  `border`, `bg` are RGB565; `cur_icon`/`fc_icon` are icon sizes in px. Do not upload a
  LittleFS image to install it — that would overwrite the stock fonts/config; the JSON is
  compiled into the app image instead.
- Wi-Fi setup AP fallback: if the saved network is empty or cannot be joined within 25 s,
  the device opens an open AP named `SmallTV-ALT-<chipid>` with a captive portal at
  `http://192.168.4.1/` (same page as the STA web UI).
- Recovery gesture: three short power cycles (before one minute of uptime) force the AP
  setup mode; the web page also has a *Restart in AP setup mode* button. This recovery
  mode skips display initialization entirely.
- Boot-failure rescue: counters in LittleFS and RTC memory are incremented before the
  display is touched and cleared only after 60 s of stable operation (or on a deliberate
  reboot/OTA update). If the device resets before that 3 times in a row (for example
  because display init hangs or crashes), the next boot skips the display and starts the
  open AP + web server directly, so `/update` stays reachable. The RTC-memory counter is
  checked before LittleFS is mounted, so even a filesystem failure still reaches the AP;
  that earliest rescue path skips LittleFS/config and serves the OTA page with defaults.
- OTA updater built in (`Update.begin(maxSketchSpace)` + `Update.end(true)`); it accepts
  the same combined eboot+app `.bin` as the stock updater.
- Forecast icons are alpha-blended and bilinearly scaled/centered at runtime. Partial
  redraws overwrite each glyph's
  full advance cell (background + text atomically) instead of clearing whole bands first,
  and only erase stale regions outside the new text (including narrow variable-advance
  digits), so seconds, minute and date changes update without
  flashing and without stale digit fragments.
- HTML/JS simulator in `simulator/`: a standalone 240×240 canvas simulation of the
  device UX using the same VLW fonts (bundled for the simulator), RLE icons, layouts and
  style/finance schemas. It supports the full set of device screens — Weather clock,
  Finance, boot/listing messages, AP setup, recovery and power-off — plus the Apps stay/
  cycle mode and Finance symbol cycling/colors. It runs the live clock, Open-Meteo and
  Binance/Tencent live fetches (simulator live quotes refresh every 10 min by default,
  configurable) with sample fallbacks, brightness/night dimming,
  Core General/Network/Files/Firmware/Info and Weather Style/Data and Finance Source/Style tabs, simulated AP/STA/OTA/recovery
  flows, baked theme selection by basename, and live per-element style editing. The Style
  tab can copy/download/load style JSON (pretty-printed in the same layout as the baked
  themes) and send it to a device's `/api/style/upload`. Open `simulator/index.html`
  directly in a browser; assets are embedded in `simulator/assets.js` (regenerate with
  `python3 scripts/gen_sim_assets.py`).

## Build

Requirements: PlatformIO Core (already installed here in `~/.platformio`) with the
`espressif8266` platform, plus Python 3 + Pillow only if you want to regenerate assets.
The `brotli` CLI is used when available to compress the embedded web page (falls back to
gzip otherwise).

```sh
cd firmwares/geekmagic/ultra
./scripts/build.sh
# -> dist/smalltv-ultra-alt-<YYYY-MM-DD HH_MM>.bin (eboot @ 0x0 + app @ 0x1000)
```

Manual build: `~/.platformio/penv/bin/pio run` (output
`.pio/build/smalltv-ultra/firmware.bin`).

Each build embeds a local-time version `YYYY-MM-DD HH:MM`; the image filename uses that timestamp with `:` replaced by `_`. With icons, custom fonts and the web UI offloaded to LittleFS the combined image is ~446 KB, leaving ample OTA headroom; the flash split is the stock 4 MB / 3 MB LittleFS layout
(`eagle.flash.4m3m.ld`), and the eboot bootloader is byte-identical to the stock one.

Generate the offloaded LittleFS asset files with:

```sh
python3 scripts/gen_offload_assets.py
# -> dist/offload/apps/{common,weather}/...
```

`./upload.sh <device-ip>` performs the complete install: it flashes the newest
`dist/smalltv-ultra-alt-*.bin`, waits for the reboot, regenerates `dist/offload/` when
Pillow is available, uploads the app assets under `/apps/common/` and `/apps/weather/`
(common shell/css/js/tabs/fonts, weather icons/tabs/js), verifies their sizes, and
removes the old root-level `/css`, `/js`, `/tabs`, `/icons` and `/fonts` copies. You can
still install files manually from the **Files** tab. Missing protected asset files are
accepted; once installed they are protected like the stock `.vlw` files (updates prompt
for confirmation). Stock boot fonts (`Alibaba20.vlw`, `apps.vlw`), boot counter
(`alt_boot`) and config JSON files remain in the root for boot/emergency recovery and
stock-firmware compatibility. Until assets are uploaded the display uses the stock
fallback font and skips icons; if the web artifacts are missing the embedded recovery
page remains available (with OTA upload and full-FS restore).

`./upload.sh <device-ip> --assets-only` re-uploads just the assets (regenerating them
unless `--no-regen` is passed); `--no-assets` flashes firmware only; an explicit
firmware path argument still performs a firmware-only upload (for example a stock
restore `.bin`).

### Assets

`assets/stock/` contains the transparent 128×128 weather icons (`n01d…n50d.png`), the
Automate WOFF2 sources (`AutomateRegularW00.woff2`, `AutomateLightW00.woff2`), the
Automata OTF trial sources (`AutomataTRIALCopyrightEnricoSogari-*.otf`) and the Digital-7
Mono TTF (`digital-7 (mono).ttf`).
Runtime UI text uses the device LittleFS `.vlw` fonts `Alibaba20` and `apps` plus the
five offloaded custom `.vlw` fonts; the simulator bundles the same fonts.
`scripts/gen_offload_assets.py` produces the uploadable `dist/offload/` tree:

- `apps/weather/icons/alt_icons.bin` — magic `AIC1` header + 9 × (offset, length, w, h) entries +
  RGB565 + 4-bit alpha run-length icon data (24-bit runs: count/alpha/RGB565; 9 icons at
  64×64, composited and bilinearly scaled at runtime for current and forecast);
- `apps/common/fonts/AutomateRegular.vlw`, `apps/common/fonts/AutomateLight.vlw`,
  `apps/common/fonts/AutomataRegular.vlw`, `apps/common/fonts/AutomataLight.vlw`,
  `apps/common/fonts/Digital7Mono.vlw` —
  standard VLW v11 fonts rasterized at 43 px digit height with digits, `:`, `-`, `°`,
  weekday/NOW letters. The Automate `:` glyph's horizontal padding is cropped by
  `AUTOMATE_COLON_PAD_CROP` (0.5) in `scripts/gen_assets.py` without scaling the dots.
  Automata lacks `:`, `-` and `°`; its `:` is generated as two circular dots, with its
  advance cropped by `AUTOMATA_COLON_WIDTH_CROP` (0.4), while `-` and `°` still fall back
  to `Alibaba20` on device/simulator. Digital7Mono lacks `°`, which also falls back, and
  its colon advance is scaled to `colon_width_scale` (0.3);
- `apps/common/{index.html, css/app.css,
  js/{overlay,vlw-viewer,help,app,general-app,preview-app}.js,
  tabs/{device,general,preview}.html}.gz` — common gzip-compressed web shell/core artifacts
  including the General settings and Preview tab logic;
- `apps/weather/{js/{icon-viewer,style-app,data-app}.js, tabs/{style,data}.html}.gz` —
  clock/weather app-specific gzip-compressed web logic and Style/Data tab fragments;
- `apps/finance/{js/finance-app.js, tabs/finance.html, tabs/style.html}.gz` — finance app-specific web
  settings tab and logic. The firmware serves `/` from `/apps/common/index.html.gz`,
  `/apps/common/*` and `/apps/weather/*` from LittleFS with `Content-Encoding: gzip`, with
  the embedded recovery fallback if files are absent. Fonts and `alt_icons.bin` stay
  uncompressed because the firmware reads them directly.

`scripts/gen_assets.py` still produces `src/assets/icons.h` for the simulator/offload
generator. Re-run `python3 scripts/gen_assets.py` and
`python3 scripts/gen_offload_assets.py` (needs Pillow; WOFF2 decoding falls back to
`woff2_decompress` if Pillow's FreeType lacks Brotli) after changing sizes or sources.

## Flash it

> The USB-C port is power only. The only software path into the device is the web updater;
> the serial pads are inside the case. Keep the power connected while updating, and keep
> a full flash backup if you can open the device.

1. Put the device on the same 2.4 GHz Wi-Fi as your computer and find its IP.
2. Upload the newest `dist/smalltv-ultra-alt-*.bin` to the device's `/update` endpoint:

   ```sh
   ./upload.sh <device-ip-or-host>

   `upload.sh` uses the newest image in `dist/`, flashes it, waits for the reboot,
   then uploads and verifies the LittleFS offload assets. Pass `--no-assets` to flash
   firmware only, `--assets-only` to update assets without flashing, or an explicit
   firmware path as the second argument for a firmware-only upload (such as a stock
   restore `.bin`).
   ```

   This works against both the stock firmware and this firmware (an optional
   `http://` prefix or port is accepted). The equivalent raw request is:

   ```sh
   curl -F "firmware=@\"dist/smalltv-ultra-alt-2026-12-31 01_08.bin\"" "http://<device-ip>/update"
   ```

   The stock `Updater` stages the image after the current sketch and eboot copies it to
   `0x0` on reset. The available staging space is `1 MB − current sketch size`; for
   Ultra-V9.0.50 that is 544 768 bytes and for Ultra-V9.0.55 532 480 bytes; this image
   is ~456 KB. If your stock version refuses it with `Not Enough Space`, use the
   bridge path below.
3. **Bridge path (alternative, tested by the community):** upload the frozen jailbreak
   bridge from [u1pns/smalltv-ultra](https://github.com/u1pns/smalltv-ultra)
   (`firmware/jailbreak/smalltv-ultra-jailbreak-v0.1.2.bin`) through the stock
   `/update` page, join its `SmallTV-Setup-<chipid>` AP, log in (`admin` / `kapifo`) and
   upload this firmware there. The bridge only checks that the bootloader matches — ours
   does (same stock eboot).
4. After the restart the device joins the Wi-Fi saved in the stock settings (or opens
   `SmallTV-ALT-<chipid>` if none / AP mode was forced) and should display the new UI
   immediately, reusing the stock city and unit settings.

## Web page and API

On the device IP, `http://smalltv-ultra-alt.local/` (mDNS), or `http://192.168.4.1/` in AP mode:

| Route | Purpose |
|---|---|
| `GET /` | configuration page |
| `GET /api/finance`, `POST /api/finance` | read/update finance symbols, cycle/refresh intervals and stay index |
| `GET /api/apps`, `POST /api/apps` | read/update active app, stay/cycle mode and app cycle interval |
| `GET /api/status` | JSON status/settings, including active app/finance quote state, `uptime_s`, adaptive NTP fields (`sync_min`, `sync_drift_ms`, `sync_skew_ppm`, `syncs`) and weather-service stats (`weather_at`, `weather_ms`, `weather_http`, `weather_host`, `weather_path`, etc.) |
| `POST /api/config` | save `lat,lon,city,unit,refresh,brt,nen,nstart,nend,nb2,tzm,tzo` |
| `GET /api/style`, `POST /api/style` | read/write runtime per-element font/size/weight/color style (`/config/weather/style.json`); includes `themes` names and active `theme` |
| `GET /api/style/defaults` | read the baked-in default theme values from `assets/themes/*.json` |
| `POST /api/theme?name=<basename>` | apply a baked-in theme by its file basename |
| `POST /api/style/upload` | upload a style `.json` as multipart form file (field `style` or any file field; max 2 KB) |
| `POST /api/wifi` | save `ssid,pass` and restart |
| `GET /api/scan` | Wi-Fi scan results |
| `GET /api/search?q=…` | city search (Open-Meteo geocoding) |
| `POST /update` | OTA upload (multipart, any file field, e.g. `firmware=@…`) |
| `GET /api/files?path=/`, `GET /api/file?path=…` | list/download LittleFS files |
| `GET /api/file/view?path=…` | stream a file inline as `text/plain` (legacy helper; the UI viewer uses `/api/file`) |
| `GET /api/files/archive[?path=/folder]` | stream full FS or folder `.tar` |
| `POST /api/files/upload?path=…` | upload one file (multipart) |
| `POST /api/files/restore?confirm=replace` | replace entire LittleFS from a streamed tar (multipart; UI decompresses `.tgz` first) |
| `POST /api/files` | `op=mkdir|rename|delete` |
| `POST /api/reboot`, `POST /api/apmode` | reboot / boot into AP setup |

There is no login (the stock Ultra also has none); do not expose the device to the
internet. The AP is open and only meant for setup.

## Firmware updates after flashing

Open the web page and upload a new combined `.bin` in *Firmware update*, or run
`./upload.sh <device-ip-or-host>` to flash the newest image and reinstall/update the
LittleFS offload assets (pass `--no-assets` for firmware only, or a specific image path
for a stock restore `.bin`). The
stager lives in the free part of the 1 MB app area; the maximum next image is printed by
`scripts/build.sh` (585 728 bytes for the current ~456 KB image; stock V9.0.55 staging is
532 480 bytes) — keep images below the applicable limit and keep the power stable
during and right after the upload. The uploader validates the image header and rejects an
app-only `firmware.bin` from PlatformIO: always upload the combined eboot+app file from
`dist/` (the same format as the official GeekMagic `.bin`).

## Notes and limitations

- 24-hour time only; weekday names are English (`SUN…SAT`).
- Shows current condition icon, NOW (current temp + today high-low) and three forecast highs/lows; no humidity/pressure/wind
  pages, no photo album/GIF theme, no stock theme rotation. (The stock LittleFS and its
  files are left untouched, so going back to the stock firmware via UART/backup remains
  possible.)
- Weather cells show daily highs (orange) above lows (blue); positive values have no `+`.
- The firmware uses ~46.6 KB static RAM (58 % of DRAM, including a 4.35 KB icon file
  buffer) and does not use TLS; weather and geocoding are plain HTTP to
  `api.open-meteo.com` / `geocoding-api.open-meteo.com`, same endpoints the stock firmware
  uses. Runtime VLW rendering keeps only one source glyph buffered at a time (~4.8 KB).
- Icons/fonts are extracted from GeekMagic's stock firmware for this personal
  modification; the GeekMagic assets remain their authors' property.
- Going back: the stock LittleFS is never modified, so uploading an official
  `FW-Smalltv-Ultra-*.bin` (all are under the ~532 KB staging limit) through this
  firmware's *Firmware update* page restores the stock firmware and its settings.

## LittleFS multi-app layout

Boot/core files stay in the root so emergency rollback is unchanged:

```
/
  alt.json, alt_boot, config.json            (core/boot runtime settings)
  Alibaba20.vlw, apps.vlw                    (stock boot/fallback fonts)
  config/
    common/  brt.json, timebrt.json
    finance/ config.json (symbols, cycle_s, refresh_min, row_gap, stay, colors)
    weather/ style.json, city.json, lon.json, unit.json, w_i.json
  apps/
    common/
      index.html.gz
      css/app.css.gz
      tabs/{device,general,preview}.html.gz
      js/{overlay,vlw-viewer,help,app,general-app,preview-app}.js.gz
      fonts/{AutomateRegular,AutomateLight,AutomataRegular,AutomataLight,Digital7Mono}.vlw
    weather/
      icons/alt_icons.bin
      js/{icon-viewer,style-app,data-app}.js.gz
      tabs/{style,data}.html.gz
    finance/
      js/finance-app.js.gz
      tabs/{finance,style}.html.gz
```

`style.json`, `city.json`, `lon.json` and the other stock config files are migrated
automatically from their legacy locations into `/config/weather/` or `/config/common/`.
Runtime lookups prefer the new `apps/common/fonts`, `apps/weather` and `config/*` paths
and fall back to legacy `/fonts`, `/apps/weather/fonts`, `/icons` and root JSON paths;
legacy `/css/*`, `/js/*`, `/tabs/*` URLs are mapped to `apps/common`/`apps/weather` for
compatibility. The embedded recovery page, stock boot fonts, core `alt.json`/`alt_boot`
and `/config.json` remain independent of `/apps` and `/config`.

### Diagnostics & stability

- **Application logging:** the Files tab checkbox (off by default, persisted as `log_enabled` in `/alt.json`) enables `/var/app.log`. Entries carry local timestamps and record upstream HTTP failures (Open-Meteo, Binance, Tencent quote/kline) with URL/status/duration/heap details, boot reset reason, preview capture heap, 60-second heap/max-block/fragmentation telemetry and `LOW HEAP` warnings below 9000 bytes. The log rotates to `/var/app-old.log` once it exceeds 50 KiB.
- **Reboot-safe finance throttling:** `/config/finance/state.json` stores per-symbol last-attempt wall-clock times and the last successful quote/chart snapshot. After a reboot, cached quotes display immediately while upstream requests wait for valid NTP time and respect the configured refresh interval instead of re-fetching all symbols immediately.
- **Preview memory:** the preview band buffer is allocated on demand in heap (`240 × 4` pixels, ~1.9 KiB) and freed after each capture; the previous 7.7 KiB static framebuffer is gone. Unchanged screens return `304` without rendering.

## Files

```
platformio.ini           build config (esp12e, 4m3m split, TFT_eSPI setup flags)
src/main.cpp             boot, Wi-Fi state machine, NTP/time, weather scheduling, UI ticks
src/timesync.{h,cpp}     adaptive SNTP poll interval + drift measurement
src/config.{h,cpp}       stock config import + /alt.json persistence
src/weather.{h,cpp}      Open-Meteo forecast + geocoding, WMO→icon mapping
src/ui.{h,cpp}           ST7789 layout, RLE icon blitter, styled VLW text renderer
src/vlw.{h,cpp}          runtime stock .vlw loader + scaled alpha glyph renderer
src/style.{h,cpp}        weather-app /config/weather/style.json style model + baked-in defaults/validation
src/finance.{h,cpp}      finance app: config, Binance klines fetch, 24h sparkline UI
src/responsive_client.h  shared web-responsive WiFiClient for HTTP fetches
src/preview.{h,cpp}      band software display snapshot renderer + /api/preview stream (dirty version, 304)
src/applog.{h,cpp}       /var/app.log writer, 50 KiB rotation, heap/low-memory telemetry
src/web.{h,cpp}          ESP8266WebServer routes, OTA, AP DNS, /api/style, /api/preview
src/webpage.h            generated compressed recovery fallback page (embedded; used if the FS web shell is missing)
src/assets/icons.h       generated icon data (simulator / offload generator input)
src/assets/themes.h      generated baked-in theme JSON header
assets/themes/           baked-in theme style JSON files (selected by basename)
assets/web/               web UI sources: index.html, css/app.css, js/{overlay,vlw-viewer,icon-viewer,help,app,general-app,preview-app,style-app,data-app,finance-app}.js, tabs/{general,preview,finance,finstyle,style,data,device}.html, fallback.html
assets/stock/            stock icons + fonts (Automate/Automata/Digital7 sources) used by scripts/gen_assets.py
scripts/font_convert.py  WOFF2/OTF/TTF → VLW conversion helpers
scripts/gen_assets.py    asset conversion helpers + simulator icon header generator
scripts/gen_offload_assets.py generates dist/offload/apps/{common,weather}/ assets
scripts/embed_style.py   embeds assets/themes/*.json into src/assets/themes.h before build
scripts/embed_webpage.py compresses assets/web/fallback.html into src/webpage.h before build
scripts/gen_version.py   generates build_version.h + simulator/version.js timestamp
scripts/gen_sim_assets.py simulator asset bundle generator (base64 VLW + icon RLE)
scripts/build.sh         build + copy to dist/ + size/MD5/fit checks
upload.sh                full install: flash dist/ image, wait reboot, upload/verify LittleFS assets
simulator/               standalone HTML/JS device simulator + style playground
preview.png              rendered preview of the UI
```
