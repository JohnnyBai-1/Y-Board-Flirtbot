# Third-Party Notices

Y-Board-Flirtbot builds on the following third-party open-source projects. Their
copyright notices and licenses are reproduced below in summary form. Full
license texts are available in each component's source tree.

## AI Voice Chat Core

### Xiaozhi ESP32 (`78/xiaozhi-esp32`)
- **License:** MIT
- **Copyright:** Copyright (c) 2024 Xiaoxia
- **Source:** https://github.com/78/xiaozhi-esp32
- **Usage:** The AI voice chat engine (vendored under `source/components/xiaozhi_ai/`), providing MQTT/WebSocket signaling, Opus codec integration, the device state machine, and the AutoStop continuous-conversation mode.

### esp-wifi-connect (`78/esp-wifi-connect`)
- **License:** MIT
- **Source:** https://github.com/78/esp-wifi-connect
- **Usage:** Wi-Fi provisioning (captive portal) and station connection.

### esp-ml307 (`78/esp-ml307`)
- **License:** Apache 2.0
- **Source:** https://github.com/78/esp-ml307
- **Usage:** 4G/LTE modem interface (included for build compatibility; unused on Y-Board).

## Espressif Components

### ESP-IDF
- **License:** Apache 2.0
- **Source:** https://github.com/espressif/esp-idf
- **Usage:** The base firmware framework (FreeRTOS, Wi-Fi, NVS, HTTP server, I2S, USB Serial JTAG, mbedTLS).

### Arduino-ESP32 (`espressif/arduino-esp32`)
- **License:** LGPL 2.1 (core), with some libraries under their own licenses
- **Source:** https://github.com/espressif/arduino-esp32
- **Usage:** Arduino API compatibility layer used by the FlirtBot feature code (Wire, SPI, SD, Preferences).

### esp_audio_codec (Opus)
- **License:** Apache 2.0 (wrapper); Opus codec itself is BSD 3-Clause
- **Source:** https://github.com/espressif/esp-adf-libs (Opus: https://opus-codec.org)
- **Usage:** Opus audio encoding/decoding for the AI voice stream.

### esp-sr / WakeNet
- **License:** ESPRESSIF MIT License, with permission limited to use on
  Espressif products; distributed models remain under Espressif's accompanying
  license terms.
- **Source:** https://github.com/espressif/esp-sr
- **Usage:** The wake-word edition enables AFE and the bundled WakeNet9 model
  wn9_hiesp (“Hi ESP”). The FlirtBot AI Mode edition disables WakeNet/AFE
  and uses only the audio input path with server-side voice detection.

### esp_codec_dev
- **License:** Apache 2.0
- **Source:** https://github.com/espressif/esp-adf-libs
- **Usage:** Audio codec device abstraction.

### cJSON
- **License:** MIT
- **Source:** https://github.com/DaveGamble/cJSON
- **Usage:** JSON parsing/serialization.

## Display Libraries (FlirtBot OLED)

### Adafruit GFX Library
- **License:** BSD 3-Clause
- **Source:** https://github.com/adafruit/Adafruit-GFX-Library

### Adafruit SSD1306
- **License:** BSD 3-Clause
- **Source:** https://github.com/adafruit/Adafruit_SSD1306

### Adafruit BusIO
- **License:** MIT
- **Source:** https://github.com/adafruit/Adafruit_BusIO

### LVGL
- **License:** MIT
- **Source:** https://github.com/lvgl/lvgl

## BYU Y-Board

The Y-Board is a custom ESP32-S3 board produced by Brigham Young
University. Y-Board-Flirtbot is firmware that runs on that hardware. It does **not**
include or redistribute any BYU-provided library code or course materials.
Students using this project are responsible for complying with their course's
academic-integrity policies.
