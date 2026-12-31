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
  `assets/stock/icons/`, antialiased alpha + RGB565 run-length encoded into flash), not
  replacement clip art.
  V9.0.55 ships a single day-icon set (no night variants); the firmware uses it, as does
  stock;
- has no outer border/perimeter; only single 1px internal grid lines separate the clock
  and the four cells below;
- shows each forecast's **low** temperature (blue) with the **high above it** (orange);
- digits use the stock current-temperature font (DX60) with normalised digit heights/baselines;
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
| Time (`HH:MM`, seconds) | `(8, time_y)`, stock configured clock font filling the full width up to `x=232` (baked style: 52 px DD120; white hour, green colon+minutes, magenta seconds); seconds bottom-aligned with the clock digits |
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
- Boot messages use the embedded boot/status font (printable ASCII, no dropped
  lowercase letters) and the connected IP screen stays visible for 5 seconds.
- Weather from [Open-Meteo](https://open-meteo.com/) over plain HTTP (no API key):
  current condition + icon, plus today's high/low (shown as NOW) and the next three
  daily high/low forecasts.
- Time from NTP (`pool.ntp.org`, `time.google.com`, `time.cloudflare.com`); if NTP is
  blocked, the clock falls back to the weather server's HTTP `Date` header.
- Reads the existing stock configuration on first boot: `config.json` (Wi-Fi),
  `lon.json` (latitude/longitude), `city.json` (city name / lookup fallback), `unit.json`
  (°C/°F), `brt.json` (brightness), `timebrt.json` (night dimming), `w_i.json` (weather
  interval). Its own overrides are saved to `/alt.json`.
- Web configuration page (dark theme, mobile friendly, tabbed **Network / Weather /
  Time / Style / Firmware**):
  - Network: Wi-Fi SSID scan + password, save & restart, AP setup mode;
  - Weather: city search (Open-Meteo geocoding), direct lat/lon entry, °C/°F, refresh interval;
  - Time: brightness slider, night dimming window, manual UTC offset option;
  - Style: table layout with Element / Font / Size / Weight / Color / Accent columns for
    clock hour, seconds, date, date weekday, weekday, high, low and current temp, plus
    current/forecast icon sizes, bottom margin (default 2 px), grid line colour and
    background. Date and Date Weekday sizes set the ratio of the auto-fitted date line;
    Weekday sizes the forecast/NOW cell labels;
  - Firmware: OTA upload, reboot.
- Runtime style rendering: the stock LittleFS `.vlw` fonts (`DX60`, `DD120`, `Alibaba20`,
  `apps`) are read on demand (glyph metrics + bitmap scaling in RAM, no full font loaded),
  so switching families/sizes costs no extra app flash and keeps the image below the
  stock OTA limit. Five additional fonts, `AutomateRegular`, `AutomateLight`,
  `AutomataRegular`, `AutomataLight` and `Digital7Mono`, are converted from the WOFF2/OTF
  and TTF sources in `assets/stock/fonts/` at build time and embedded in app flash as
  LZSS-compressed 4-bit-alpha glyphs (~26 KB total), so they need no LittleFS files. The
  Automata trial subset lacks `:`, `-` and `°`; a two-round-dot `:` is generated at build
  time, while `-` and `°` fall back to `Alibaba20`. Digital7Mono lacks `°`, so it also
  falls back to `Alibaba20` for that glyph. Current temp uses
  the same style attributes as the other temp entries;
  current/forecast icon sizes are separate fields. Boot/status messages use the embedded
  boot font (printable ASCII) directly. Missing glyphs fall back to `Alibaba20`; bold is
  synthetic (1 px offset). Style is persisted to `/style.json`.
- Baked-in themes: style JSON files live in [`assets/themes/`](assets/themes). The
  PlatformIO pre-build script [`scripts/embed_style.py`](scripts/embed_style.py) compiles
  every `*.json` into `src/assets/themes.h`; the firmware defaults to the first theme
  (sorted by basename) and the Style tab lets you select them by file basename
  (`default-style`, `default-style-2`, …) via **Apply Theme** or
  `POST /api/theme?name=<basename>`. There is no theme creation/deletion/management;
  theme files are baked into the image. Runtime `/style.json` (saved from the web UI or
  uploaded over `/api/style/upload`) overlays the baked-in baseline; manual style edits
  clear the selected theme name. Use **Style → Reset defaults** (or
  `GET /api/style/defaults`) to reload the default theme values without reflashing. The
  JSON schema matches `/api/style`: `f` font id
  (`0 = DX60`, `4 = DD120`, `5 = Alibaba20`, `6 = apps`, `7 = AutomateRegular`,
  `8 = AutomateLight`, `9 = AutomataRegular`, `10 = AutomataLight`,
  `11 = Digital7Mono`; legacy AF IDs are remapped to `DX60` on load), `s` cap height px,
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
  and only erase stale regions outside the new text (including variable-advance digits
  such as DD120's narrow `1`), so seconds, minute and date changes update without
  flashing and without stale digit fragments.
- HTML/JS simulator in `simulator/`: a standalone 240×240 canvas simulation of the
  device UX using the same stock VLW fonts and embedded Automate/Automata/Digital7Mono
  fonts, RLE icons, layout and style schema. It runs
  the live clock, Open-Meteo or sample weather, brightness/night dimming, Network/Weather/
  Time/Style/Firmware tabs, simulated AP/STA/OTA/recovery flows, baked theme selection by
  basename, and live per-element style editing. The Style tab can copy/download/load
  style JSON (pretty-printed in the same layout as the baked themes) and
  send it to a device's `/api/style/upload`. Open `simulator/index.html` directly in a browser; assets are embedded in
  `simulator/assets.js` (regenerate with `python3 scripts/gen_sim_assets.py`).

## Build

Requirements: PlatformIO Core (already installed here in `~/.platformio`) with the
`espressif8266` platform, plus Python 3 + Pillow only if you want to regenerate assets.

```sh
cd firmwares/geekmagic/ultra
./scripts/build.sh
# -> dist/smalltv-ultra-alt-<YYYY-MM-DD HH_MM>.bin (eboot @ 0x0 + app @ 0x1000)
```

Manual build: `~/.platformio/penv/bin/pio run` (output
`.pio/build/smalltv-ultra/firmware.bin`).

Each build embeds a local-time version `YYYY-MM-DD HH:MM`; the image filename uses that timestamp with `:` replaced by `_`. The combined image is ~508 KB (519 760 bytes); the flash split is the stock 4 MB / 3 MB LittleFS layout
(`eagle.flash.4m3m.ld`), and the eboot bootloader is byte-identical to the stock one.

### Assets

`assets/stock/` contains the transparent 128×128 weather icons (`n01d…n50d.png`),
the stock UI font used only at build time to bake the embedded boot/status font subset,
the Automate WOFF2 sources (`AutomateRegularW00.woff2`, `AutomateLightW00.woff2`), the
Automata OTF trial sources (`AutomataTRIALCopyrightEnricoSogari-*.otf`) and the
Digital-7 Mono TTF (`digital-7 (mono).ttf`).
Runtime UI text uses the device LittleFS `.vlw` fonts `DX60`, `DD120`, `Alibaba20` and
`apps`, plus the embedded Automate/Automata/Digital7Mono fonts; the simulator bundles the
same fonts.
`scripts/gen_assets.py` produces:

- `src/assets/icons.h` — RGB565 + 4-bit alpha run-length encoded icons (24-bit runs:
  count/alpha/RGB565; 9 icons at 64×64, composited and bilinearly scaled at runtime for
  current and forecast);
- `src/assets/fonts.h` — embedded boot/status font subset (printable ASCII; runtime
  digits/letters are rendered from the stock LittleFS `.vlw` files through `src/vlw.cpp`);
- `src/assets/embedded_fonts.h` — LZSS-compressed 4-bit-alpha glyph data for the five
  Automate/Automata/Digital7Mono fonts (rasterized at 43 px digit height; digits, `:`,
  `-`, `°`, weekday/NOW letters). The Automate `:` glyph's horizontal padding is cropped
  by `AUTOMATE_COLON_PAD_CROP` (0.5) in `scripts/gen_assets.py` without scaling the dots.
  Automata lacks `:`, `-` and `°`; its `:` is generated as two circular dots, with its
  advance cropped by `AUTOMATA_COLON_WIDTH_CROP` (0.4), while `-` and `°` still fall back
  to `Alibaba20` on device/simulator. Digital7Mono lacks `°`, which also falls back, and
  its colon advance is scaled to `colon_width_scale` (0.3).

Re-run with `python3 scripts/gen_assets.py` (needs Pillow; WOFF2 decoding falls back to
`woff2_decompress` if Pillow's FreeType lacks Brotli) after changing sizes or sources.

## Flash it

> The USB-C port is power only. The only software path into the device is the web updater;
> the serial pads are inside the case. Keep the power connected while updating, and keep
> a full flash backup if you can open the device.

1. Put the device on the same 2.4 GHz Wi-Fi as your computer and find its IP.
2. Upload the newest `dist/smalltv-ultra-alt-*.bin` to the device's `/update` endpoint:

   ```sh
   ./upload.sh <device-ip-or-host>

   `upload.sh` automatically uses the newest image in `dist/`; you can also pass an
   explicit path as the second argument.
   ```

   This works against both the stock firmware and this firmware (an optional
   `http://` prefix or port is accepted). The equivalent raw request is:

   ```sh
   curl -F "firmware=@\"dist/smalltv-ultra-alt-2026-12-31 01_08.bin\"" "http://<device-ip>/update"
   ```

   The stock `Updater` stages the image after the current sketch and eboot copies it to
   `0x0` on reset. The available staging space is `1 MB − current sketch size`; for
   Ultra-V9.0.50 that is 544 768 bytes and for Ultra-V9.0.55 532 480 bytes; this image
   is 519 760 bytes. If your stock version refuses it with `Not Enough Space`, use the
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
| `GET /api/status` | JSON status/settings |
| `POST /api/config` | save `lat,lon,city,unit,refresh,brt,nen,nstart,nend,nb2,tzm,tzo` |
| `GET /api/style`, `POST /api/style` | read/write runtime per-element font/size/weight/color style (`/style.json`); includes `themes` names and active `theme` |
| `GET /api/style/defaults` | read the baked-in default theme values from `assets/themes/*.json` |
| `POST /api/theme?name=<basename>` | apply a baked-in theme by its file basename |
| `POST /api/style/upload` | upload a style `.json` as multipart form file (field `style` or any file field; max 2 KB) |
| `POST /api/wifi` | save `ssid,pass` and restart |
| `GET /api/scan` | Wi-Fi scan results |
| `GET /api/search?q=…` | city search (Open-Meteo geocoding) |
| `POST /update` | OTA upload (multipart, any file field, e.g. `firmware=@…`) |
| `POST /api/reboot`, `POST /api/apmode` | reboot / boot into AP setup |

There is no login (the stock Ultra also has none); do not expose the device to the
internet. The AP is open and only meant for setup.

## Firmware updates after flashing

Open the web page and upload a new combined `.bin` in *Firmware update*, or run
`./upload.sh <device-ip-or-host>` (pass a path as a second argument to upload a
specific image, e.g. a stock restore `.bin`). The
stager lives in the free part of the 1 MB app area; the maximum next image is printed by
`scripts/build.sh` (currently 532 480 bytes) — keep images below that and keep the power stable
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
- The firmware uses ~40.3 KB static RAM (49.1 % of DRAM) and does not use TLS; weather and
  geocoding are plain HTTP to `api.open-meteo.com` / `geocoding-api.open-meteo.com`, same
  endpoints the stock firmware uses. Runtime VLW rendering keeps only one source glyph
  buffered at a time (~4.8 KB).
- Icons/fonts are extracted from GeekMagic's stock firmware for this personal
  modification; the GeekMagic assets remain their authors' property.
- Going back: the stock LittleFS is never modified, so uploading an official
  `FW-Smalltv-Ultra-*.bin` (all are under the ~532 KB staging limit) through this
  firmware's *Firmware update* page restores the stock firmware and its settings.

## Files

```
platformio.ini           build config (esp12e, 4m3m split, TFT_eSPI setup flags)
src/main.cpp             boot, Wi-Fi state machine, NTP/time, weather scheduling, UI ticks
src/config.{h,cpp}       stock config import + /alt.json persistence
src/weather.{h,cpp}      Open-Meteo forecast + geocoding, WMO→icon mapping
src/ui.{h,cpp}           ST7789 layout, RLE icon blitter, styled VLW text renderer
src/vlw.{h,cpp}          runtime stock .vlw loader + scaled alpha glyph renderer
src/style.{h,cpp}        /style.json per-element style model + baked-in defaults/validation
src/web.{h,cpp}          ESP8266WebServer routes, OTA, AP DNS, /api/style
src/webpage.h            generated gzipped configuration page from assets/webpage.html
src/assets/icons.h       generated icon data
src/assets/fonts.h       embedded fallback message font subset
src/assets/embedded_fonts.h generated embedded Automate/Automata/Digital7Mono font glyph data
src/assets/themes.h      generated baked-in theme JSON header
assets/themes/           baked-in theme style JSON files (selected by basename)
assets/webpage.html      editable gzipped configuration page source
assets/stock/            stock icons + fonts (Automate/Automata/Digital7 sources) used by scripts/gen_assets.py
scripts/font_convert.py  WOFF2/OTF/TTF → VLW / LZSS glyph conversion helpers
scripts/gen_assets.py    icon/font asset generator (Pillow)
scripts/embed_style.py   embeds assets/themes/*.json into src/assets/themes.h before build
scripts/embed_webpage.py gzips assets/webpage.html into src/webpage.h before build
scripts/gen_version.py   generates build_version.h + simulator/version.js timestamp
scripts/gen_sim_assets.py simulator asset bundle generator (base64 VLW + icon RLE)
scripts/build.sh         build + copy to dist/ + size/MD5/fit checks
upload.sh                upload dist/ image to a device IP/DNS name via /update
simulator/               standalone HTML/JS device simulator + style playground
preview.png              rendered preview of the UI
```
