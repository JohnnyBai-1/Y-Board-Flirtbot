# Hardware Reference

## Supported board

**BYU Y-Board v4** (ESP32-S3-WROOM-1 **N8R2**)

| Spec | Value |
|---|---|
| MCU | ESP32-S3-WROOM-1 |
| MCU silicon revision | ESP32-S3 v0.2 (observed in project device boot logs) |
| Flash | 8 MB |
| PSRAM | 2 MB **QUAD** (not octal), 40 MHz |
| CPU | 160 MHz (default) |
| Audio input | PDM microphone (no codec chip) |
| Audio output | I2S speaker |

> Only Y-Board v4 has been tested. Other boards are **not** marked as
> compatible.

## Pin map

### FlirtBot peripherals (in `source/main/main.cpp`)

| Peripheral | Bus | Pins |
|---|---|---|
| SSD1306 OLED | I2C0 | SDA=2, SCL=1, addr `0x3C` |
| LIS2DH12 accelerometer | I2C0 | addr `0x19` |
| MCP23017 (buttons) | I2C1 | SDA=18, SCL=17, addr `0x20` |
| SD card | SPI | CS=10, MOSI=11, MISO=13, SCK=12 |
| IR receiver | — | GPIO36 |
| APA102 RGB LED | — | data=4, clock=5 |
| Rotary encoder | — | A=37, B=38 |

### MCP23017 buttons

| Button | MCP pin |
|---|---|
| A | 7 |
| B | 8 |
| C | 9 |
| Knob press | 6 |
| Center | 10 (GPB2, active-low) |

### AI audio (in `source/components/xiaozhi_ai/boards/yboard/config.h`)

| Signal | Pin |
|---|---|
| PDM mic CLK | 41 |
| PDM mic DATA | 40 |
| I2S speaker BCLK | 21 |
| I2S speaker WS | 47 |
| I2S speaker DOUT | 14 |

### BOOT button

GPIO0. A long press during AI Mode enters Wi-Fi provisioning.

## Required vs optional

- **Required:** Y-Board v4, USB cable, Wi-Fi network with internet access,
  a Xiaozhi cloud account.
- **Optional:** microSD card (phrase library / recordings), IR remote,
  phone for the phone-control page.

> This firmware does **not** require the Cowbot (UNO) or Warhorse (Nano)
> companion boards. Those are part of the original FlirtBot project and are
> unrelated to the AI voice feature.

## Partitions

`source/partitions.csv` (8 MB flash):

| Name | Type | Offset | Size |
|---|---|---|---|
| nvs | data | 0x9000 | 0x6000 (24 KB) |
| phy_init | data | 0xf000 | 0x1000 |
| factory | app | 0x10000 | 0x600000 (6 MB) |

The app image is about 2.85 MB, leaving about 55 % free in the factory partition.
