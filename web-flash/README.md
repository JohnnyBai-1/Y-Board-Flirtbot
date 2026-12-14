# One-Click Web Flashing (ESP Web Tools)

This folder contains the files needed to flash Y-Board-AI from the browser via
[ESP Web Tools](https://esphome.github.io/esp-web-tools/).

## Files

- `index.html` — the installer page.
- `manifest.json` — describes the firmware build (ESP32-S3, merged image).
- `../firmware/y-board-ai-merged.bin` — the merged firmware image.

## Deploying on GitHub Pages

1. Push this repository to GitHub.
2. Enable GitHub Pages (Settings → Pages → deploy from the `main` branch root,
   or the `web-flash` folder as the site root).
3. Open the Pages URL. Users click **Install Firmware**, pick the serial port,
   and the merged image is flashed at offset `0x0`.

> **Note:** Web Serial requires HTTPS — GitHub Pages provides this. It also
> requires a desktop Chromium browser (Chrome/Edge/Opera); Safari and Firefox
> are unsupported.

## Why a merged image

ESP Web Tools cannot patch the flash mode/size/frequency of an ESP-IDF v4+
app image on the fly, so a single merged image (`y-board-ai-merged.bin`)
containing bootloader + partition table + app is used. It is produced with:

```bash
esptool.py --chip esp32s3 merge_bin \
  -o y-board-ai-merged.bin --flash_mode dio --flash_size 8MB \
  0x0 bootloader.bin 0x8000 partition-table.bin 0x10000 flirting.bin
```

## What it does NOT do

- It does not erase NVS, so Wi-Fi credentials and the device UUID are kept.
- It does not configure Wi-Fi or activate the device — the user does that
  afterward (see the main README).
