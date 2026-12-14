# Y-Board-Flirtbot

An independent, general-purpose **AI voice assistant** for the BYU Y-Board v4
(ESP32-S3), developed on top of the FlirtBot robot firmware and the
[Xiaozhi ESP32](https://github.com/78/xiaozhi-esp32) engine.

It provides hands-free, bilingual (English / Chinese) AI conversation for
daily chat, language learning, and exploring AI — **no programming experience
required**.

> **Author:** [Johnny Bai](https://github.com/JohnnyBai-1) — **Version:** v1.0.0

---

## What it does

- **Hands-free AI conversation** — speak naturally; the cloud detects when you
  finish, replies, and resumes listening automatically. No per-turn button.
- **Bilingual (English / Chinese)** — use any Xiaozhi agent (persona, voice,
  and language are configured on the cloud, not in firmware).
- **The robot still works** — the FlirtBot features (phrase library, OLED face
  and lip-sync, RGB animation, knob volume, recording, alarms, countdown, IR
  remote, and shake-to-switch) remain available outside AI Mode.

The guiding principle is **"add AI to the robot, not replace the robot with
AI."**

## Editions / 版本

- **FlirtBot AI Mode Edition** — this README. Keeps the robot features and adds
  push-to-start Xiaozhi conversation.
- **[Pure AI Wake-Word Edition](wake-word/README.md)** — standalone Xiaozhi
  assistant with local WakeNet9 “Hi ESP” activation. Includes its own
  [browser installer](https://johnnybai-1.github.io/Y-Board-Flirtbot/wake-word/web-flash/)
  and [v1.0.0 release](https://github.com/JohnnyBai-1/Y-Board-Flirtbot/releases/tag/wake-word-v1.0.0).

### Why wake-word and FlirtBot AI Mode are separate editions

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

## Demo Videos

- **Real-time AI conversation:** https://www.youtube.com/watch?v=pS0ONQnJiJw&t=125s
- **FlirtBot (non-real-time) features:** https://www.youtube.com/watch?v=hmQWY1yGB-U&t=2s

---

## Quick Start / 快速开始

### English

1. **Flash the firmware** — use the web installer (below) or `esptool`.
2. **Connect Wi-Fi** — long-press the center button to enter AI Mode, then
   long-press **BOOT** to open the `Xiaozhi-XXXX` hotspot and pick your network.
3. **Activate your AI** — open the [Xiaozhi console](https://xiaozhi.me/) and register the device with
   the activation code shown on the OLED / serial log.
4. **Talk** — long-press the center button to enter AI Mode; the device starts
   listening automatically. Long-press again to exit.

### 中文

1. **烧录固件** — 使用下方网页一键烧录,或用 `esptool`。
2. **连接 Wi-Fi** — 长按中央键进入 AI 模式,再长按 **BOOT** 键打开
   `Xiaozhi-XXXX` 热点并选择你的网络。
3. **激活 AI** — 打开 [小智控制台](https://xiaozhi.me/) 注册设备,输入 OLED / 串口显示的激活码。
4. **开始对话** — 长按中央键进入 AI 模式,设备会自动开始聆听。再次长按退出。

---

## One-Click Web Flash / 网页一键烧录

> Requires a desktop Chrome / Edge browser. 需要电脑 Chrome / Edge 浏览器。

1. Connect the Y-Board with a **data** USB cable. 用**数据** USB 线连接 Y-Board。
2. Open the installer page at
   https://johnnybai-1.github.io/Y-Board-Flirtbot/web-flash/ and click
   **Install Firmware**. 打开安装页,点击 **Install Firmware**。
3. Pick the serial port. 选择串口。
4. Wait for the flash to finish and the board to restart. 等待烧录完成并重启。

If the board is not detected, hold **BOOT**, tap **RESET**, release **BOOT**,
then click Install again. 若未识别,按住 **BOOT** → 按一下 **RESET** → 松开
**BOOT**,再点 Install。

The installer files live in `web-flash/` (`index.html` + `manifest.json`).

## Download / 下载

- [Release v1.0.0](https://github.com/JohnnyBai-1/Y-Board-Flirtbot/releases/tag/v1.0.0)
- [SHA-256 checksums](https://github.com/JohnnyBai-1/Y-Board-Flirtbot/releases/download/v1.0.0/SHA256SUMS.txt)

The web installer is recommended for Y-Board v4. Download the separate app
image when you already have a compatible bootloader and partition table.

---

## Hardware Requirements

**Required:** BYU **Y-Board v4** (ESP32-S3-WROOM-1 **N8R2** — 8 MB flash, 2 MB
QUAD PSRAM), a USB cable, a Wi-Fi network with internet, and a Xiaozhi cloud
account.

**Optional:** microSD card (phrase library / recordings), IR remote, a phone
for the phone-control page.

> Only Y-Board v4 is tested; other boards are **not** marked as compatible.

## Button Controls

| Input | Action |
|---|---|
| Center, long-press (1.5 s) | Enter / exit AI Mode |
| Center, short-press | In AI Mode: start/stop conversation; otherwise: emergency mode |
| BOOT (GPIO0), long-press | Wi-Fi provisioning (AI Mode only) |
| Knob, long-press | Toggle volume mode |
| Knob, short-press | Play selected phrase |
| Rotary encoder | Select phrase / adjust volume |
| Button A | Toggle language (EN/ZH) |
| Button B, hold | Record phrase voice |
| Shake (double) | Switch greeting ↔ flirting mode |

## Building from Source

See `docs/BUILD.md` (ESP-IDF 5.5.x + Arduino-ESP32 3.3.x). Release acceptance steps are documented in
`docs/HARDWARE_VERIFICATION.md`.

## System Architecture

```
source/
├── main/                    # FlirtBot robot firmware (Johnny Bai)
│   ├── main.cpp             #   setup, loop, buttons, audio, IR, LED, OLED
│   ├── phone_control.h      #   SoftAP phone-control web server
│   ├── phrase_store.h       #   phrase library on SD card
│   ├── alarm_store.h        #   scheduled playback
│   ├── countdown.h          #   countdown timer
│   └── fall_detector.h      #   LIS2DH12 fall detection
├── components/
│   ├── xiaozhi_ai/          # Xiaozhi ESP32 AI engine (vendored, MIT)
│   │   ├── ai_mode.cpp      #   Adapter: enter/exit AI Mode, resource isolation
│   │   ├── application.cc   #   state machine + AutoStop conversation
│   │   ├── audio/           #   audio service, Opus codec, audio engines
│   │   ├── boards/yboard/   #   Y-Board board definition (PDM mic + I2S speaker)
│   │   └── protocols/       #   MQTT + WebSocket signaling
│   └── flirtbot_oled/       # Adafruit GFX / SSD1306 / BusIO
└── scripts/                 # asset generation helpers
```

- **AI Mode** runs the Xiaozhi `Application` on a dedicated 16 KB task.
- On entry the FlirtBot web server + SoftAP are stopped (Wi-Fi becomes
  STA-only) and the I2S audio is handed to the AI; on exit everything is
  restored.
- Conversation uses Xiaozhi **AutoStop**: the client streams 16 kHz PCM over
  MQTT/UDP and **server-side VAD** decides when you stop speaking — no wake
  word, AFE, AEC, or local VAD required.

## Memory Optimization

- mbedTLS TLS buffers allocated in **PSRAM**.
- ESP system event task stack raised to 4096 B (Wi-Fi scan overflow fix).
- `Application::Initialize()` runs on a dedicated 16 KB task.
- AI Mode entry releases the web server (~16 KB task) and SoftAP, freeing
  ~55 KB of internal SRAM.
- Per-5-second SRAM / PSRAM / DMA / stack monitoring during AI Mode.
- The current application image is about 2.85 MB, leaving about 55% of the
  6 MB factory partition free.

## Known Issues

- **Emergency audio removed** — the emergency sound (`emergency.pcm`) was
  dropped from the release because its copyright could not be confirmed. The
  emergency mode is now visual-only (LED + OLED animation, no audio).
- **Session length** — the Xiaozhi cloud may end a long session with a
  `goodbye`; press the center button to start a new session.
- **Memory headroom** — internal SRAM can dip to ~11 KB during long TTS; use
  tools/verify_release_soak.py when collecting a formal 24-hour trend.
- **No wake word / AEC** — push-to-start + server-side VAD, not always-listening.

## Troubleshooting

See `docs/TROUBLESHOOTING.md`.

## License

MIT (see `LICENSE`). Third-party components retain their own licenses — see
`THIRD_PARTY_NOTICES.md`.

## Credits

- **Johnny Bai** — Y-Board-Flirtbot integration and the FlirtBot robot firmware.
- **BYU** — the Y-Board hardware platform.
- **[Xiaozhi ESP32](https://github.com/78/xiaozhi-esp32)** (Xiaoxia) — the AI
  voice assistant engine.
- **Espressif** — ESP-IDF, Arduino-ESP32, and audio libraries.
- **Adafruit** — GFX, SSD1306, and BusIO display libraries.
