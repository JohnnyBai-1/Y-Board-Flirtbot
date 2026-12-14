# Y-Board-Flirtbot — Pure AI Wake-Word Edition

This is the second firmware edition in the Y-Board-Flirtbot repository. It is
the standalone Xiaozhi assistant for BYU Y-Board v4 with local WakeNet9 voice
activation. It intentionally contains the AI assistant experience without the
SD phrase library, phone-control page, timers, alarms, IR remote, or FlirtBot
emergency display.

## Hardware

- BYU Y-Board v4 with ESP32-S3-WROOM-1 N8R2
- 8 MB flash and 2 MB quad PSRAM
- PDM microphone and I2S speaker
- AP102 RGB ring, SSD1306-compatible OLED, rotary encoder, center button, BOOT button

## Why this cannot run inside FlirtBot AI Mode

The current firmware cannot enable the WakeNet9 wake word while also running
the FlirtBot AI Mode design:

- The Y-Board has one PDM microphone and one I2S speaker. FlirtBot recording
  and phrase playback own those channels until entering AI Mode. WakeNet9
  requires the microphone continuously for AFE inference, so it cannot run at
  the same time as FlirtBot's audio tasks.
- The AI Mode integration deliberately disables AFE and WakeNet and uses
  push-to-start with server-side voice detection. This frees the audio engine
  and preserves internal SRAM for FlirtBot, Wi-Fi, TLS, and the web server.
- WakeNet9 and AFE need model assets and their own partition layout. The
  wake-word build uses two OTA application slots plus a 2 MB assets partition;
  the FlirtBot build uses one 6 MB factory application partition.
- A combined always-listening design would require shared audio ownership,
  WakeNet/AFE teardown and restart, a larger unified partition plan, and a new
  memory budget. It is not a simple configuration switch.

For those reasons, users select one edition at install time. Switching editions
requires the matching installer.

## Features

- Local WakeNet9 wake word: **Hi Espressif**
- Xiaozhi cloud conversation with automatic listen support
- OLED robot face and system messages
- RGB state colors for listening, speaking, connecting, and provisioning
- Center button conversation toggle
- Rotary volume control
- BOOT long-press Wi-Fi provisioning

This edition uses the built-in English **Hi Espressif** wake word. A custom
“Hi FlirtBot” model is not included.

## Install

Use the dedicated browser installer:

https://johnnybai-1.github.io/Y-Board-Flirtbot/wake-word/web-flash/

The merged image is an 8 MB complete flash image containing the bootloader,
partition table, OTA metadata, application, and WakeNet9/font assets.

1. Connect the Y-Board with a data USB cable.
2. Open the installer in desktop Chrome or Edge.
3. Click Install Firmware and choose the serial port.
4. Hold BOOT for about 1.5 seconds to enter Wi-Fi provisioning.
5. Connect to the Xiaozhi setup hotspot and configure your Wi-Fi network.
6. Register the activation code in the Xiaozhi console.
7. Say “Hi Espressif” and speak.

Switching between the FlirtBot AI Mode edition and this edition requires the
matching installer because the two firmwares use different partition layouts.

## Controls

| Input | Action |
|---|---|
| Say “Hi Espressif” | Start the assistant by voice |
| Center button | Toggle conversation |
| BOOT long-press (1.5 s) | Enter Wi-Fi configuration |
| Rotary encoder | Adjust volume |

## Downloads

- Release: https://github.com/JohnnyBai-1/Y-Board-Flirtbot/releases/tag/wake-word-v1.0.0
- Firmware: wake-word/firmware/
- Reproducible source archive: wake-word/source/
- Checksums for all release assets: wake-word/SHA256SUMS.txt

## Build from source

The release source archive excludes build output and managed components.
Use ESP-IDF 5.5.6, extract the archive, then run:

    idf.py set-target esp32s3
    idf.py build

The pinned dependency lock downloads the required managed components. The
Y-Board-specific configuration is in sdkconfig.defaults.yboard and is already
reflected in the archived sdkconfig.

## License

The standalone project is based on Xiaozhi ESP32 v2.4.2 under its MIT license.
The Y-Board board definition and integration changes are released under the
repository's MIT license. Third-party components retain their own licenses.
