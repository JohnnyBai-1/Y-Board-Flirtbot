# One-Click Web Flashing (ESP Web Tools)

This folder contains the files needed to flash Y-Board-Flirtbot from the browser via
[ESP Web Tools](https://esphome.github.io/esp-web-tools/).

## Files

- `index.html` — the installer page.
- `manifest.json` — describes the firmware build (ESP32-S3, merged image).
- `../firmware/y-board-flirtbot-merged.bin` — the merged firmware image.

## Deploying on GitHub Pages

1. Push this repository to GitHub.
2. Enable GitHub Pages from the **repository root** (`main` branch, `/` root) —
   the manifest references `../firmware/y-board-flirtbot-merged.bin`, so the
   `web-flash` folder cannot be used as the site root on its own.
3. Open `https://<user>.github.io/<repo>/web-flash/`. Users click
   **Install Firmware**, pick the serial port, and the merged image is flashed
   at offset `0x0`.

> **Note:** Web Serial requires HTTPS — GitHub Pages provides this. It also
> requires a desktop Chromium browser (Chrome/Edge/Opera); Safari and Firefox
> are unsupported.

## Why a merged image

ESP Web Tools cannot patch the flash mode/size/frequency of an ESP-IDF v4+
app image on the fly, so a single merged image (`y-board-flirtbot-merged.bin`)
containing bootloader + partition table + app is used. It is produced with:

```bash
esptool.py --chip esp32s3 merge_bin \
  -o y-board-flirtbot-merged.bin --flash_mode dio --flash_size 8MB \
  0x0 bootloader.bin 0x8000 partition-table.bin 0x10000 flirting.bin
```

## What it does NOT do

- It does not erase NVS, so Wi-Fi credentials and the device UUID are kept.
- It does not configure Wi-Fi or activate the device — the user does that
  afterward (see the main README).
