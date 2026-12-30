# geek-magic-2 — SmallTV Ultra stock state backup and V9.0.55 image

Device on the LAN as `geek-magic-2` (192.168.10.13).

- As found: stock `Ultra-V9.0.54`.
- On 2026-12-30 the official/community `FW-Smalltv-Ultra-V9.0.55.bin` image was
  downloaded here and installed through the stock `/update` page. The device
  rebooted and reports `{"m":"SmallTV-Ultra","v":"Ultra-V9.0.55"}`.
  Settings (city Zürich, lat/lon, theme 1, album settings) and uploaded
  pictures/GIFs survived the firmware update.

## What is in this folder

- `FW-Smalltv-Ultra-V9.0.55.bin` — combined stock image (eboot + app), 513 904
  bytes, MD5 `456ff5c75094fbb3232c4d2e1b29a1ca` (matches bundled `md5sum.txt`).
  Source: <https://github.com/GeekMagicClock/smalltv-ultra/issues/283>
  (attachment `FW-Smalltv-Ultra-V9.0.55.zip`).
- `FW-Smalltv-Ultra-V9.0.55.zip`, `md5sum.txt` — downloaded archive and checksum.
- `http/` — mirror of every file the stock web server exposed over HTTP on
  V9.0.54 just before the update: web UI pages (gzip), JS/CSS, stock
  fonts/icons, photo album files and GIFs (`/image`, `/gif`), and JSON
  config/state endpoints.
- `decoded/` — gunzipped copies of the gzip web assets for readability.
- `manifest.json` — per-file URL, size, sha256 and the list of probed URLs that
  returned 404.
- `post-update-v9.0.55.json` — device state endpoints captured after the update.

This preserves uploaded pictures/GIFs, settings (`city.json`, `lon.json`,
`album.json`, ...), and the stock LittleFS asset set. The Wi-Fi password is
masked by the stock web UI (`"p":"********"` on V9.0.54,
`"password_set":true` on V9.0.55).

## Why the original V9.0.54 binary is missing

The stock SmallTV Ultra firmware has **no network read-back of its firmware or
raw flash**:

- `GET /update` only serves an upload form; `POST /update` writes a new image.
- There is no `/backup`, `/download`, `/dump`, `/readflash` or file-read route
  for the flash partitions.
- The LittleFS partition (fonts/icons/web UI) is mapped at `0x100000` and
  LittleFS cannot address the app area (`0x1000..0x100000`).

So a **full stock-firmware backup cannot be made over Wi-Fi**. The only way to
read the complete 4 MB flash is via the ESP8266 UART pads inside the case:

- Pads (reported): `3V3 GND TXD0 RXD0 GPIO0 RST`
- Open the case (2 screws at the bottom), connect a 3.3 V USB-UART adapter,
  hold `GPIO0` to `GND` at power-on, and read the flash with `esptool`.
- A ready-to-use script is at [`scripts/backup-ultra.sh`](../../../../../scripts/backup-ultra.sh)
  in this repository:

  ```sh
  scripts/backup-ultra.sh /dev/cu.usbserial-XXXX firmwares/geekmagic/ultra/backup/geek-magic-2 geek-magic-2-Ultra-V9.0.55
  ```

  It writes `geek-magic-2-Ultra-V9.0.55-4mb.bin` (full 4 MB flash, including
  stock eboot, app, stock LittleFS and SDK params), verifies it against the
  device, and stores its MD5.

## Restore path without a UART backup

If the goal is only to be able to return to stock after flashing alternative
firmware, official stock images are available:

- `Ultra-V9.0.50` (latest in the official repo):
  <https://github.com/GeekMagicClock/smalltv-ultra/tree/main/Ultra-V9.0.50>
- `V9.0.55` (community attachment in issue #283):
  <https://github.com/user-attachments/files/31446925/FW-Smalltv-Ultra-V9.0.55.zip>

The V9.0.55 image is already stored in this folder and installed on the
device. V9.0.54 itself was never published and could not be backed up over
Wi-Fi; a UART dump (or the installed V9.0.55 image) is the restore reference.
