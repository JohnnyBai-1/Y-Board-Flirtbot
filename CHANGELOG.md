# Changelog

All notable changes to Y-Board-Flirtbot are documented here.

## [Wake-Word Edition 1.0.0] - 2026-12-14

### Added
- Published the standalone pure-AI Y-Board firmware as a second edition.
- Added Y-Board AFE/WakeNet9 support for the local “Hi Espressif” wake word.
- Added OLED, RGB state feedback, center-button chat toggle, rotary volume,
  and BOOT long-press Wi-Fi provisioning.
- Added a dedicated browser installer, 8 MB merged image, checksum file, and
  reproducible source archive under wake-word/.

## [1.0.0] - 2026-12-14

First stable public release.

### Changed
- Promoted the verified beta.3 firmware to the stable 1.0.0 release.
- Updated the default greeting to "Hello I'm FlirtBot"; SD migration also
  upgrades the interim "I'm FlirtBot" text from beta.3.
- Updated the installer manifest, phone control page, startup banner, and
  diagnostic tools to report version 1.0.0.
- Recorded owner-confirmed physical-board stability acceptance and retained
  the repeatable regression and soak procedure for future releases.

## [0.1.0-beta.3] - 2026-12-14

### Changed
- The default main-screen greeting is now "Hello I'm FlirtBot".
- Existing SD phrase libraries migrate a saved "Hello, I'm Cowbot" greeting to
  "I'm FlirtBot" once, while preserving the rest of the phrase library.

## [0.1.0-beta.2] - 2026-12-14

Stability candidate for hardware verification.

### Fixed
- AI Mode now stops the application event loop before resetting the protocol
  and audio state.
- Audio worker tasks are joined before Opus codecs, resamplers, timers, and
  board audio channels are released.
- Y-Board AI audio now releases both I2S channel handles on exit, allowing
  FlirtBot to recreate its speaker and microphone channels.
- Device state and one-time application listeners are reset cleanly, allowing
  repeated AI Mode entry and exit without accumulating state.

## [0.1.0-beta.1] - 2026-12-14

Initial beta release.

### Added
- Xiaozhi AI voice chat (bilingual English/Chinese) via the Xiaozhi ESP32 core.
- AI Mode resource isolation: the FlirtBot web server and SoftAP are stopped on
  entry (STA-only Wi-Fi) and restored on exit.
- AutoStop continuous conversation: after network activation the device
  auto-listens and loops listen→speak→listen using server-side VAD (no
  wake word, no AFE/AEC).
- Memory instrumentation: internal SRAM, PSRAM, DMA-capable heap, and task
  stack high-water marks are sampled every 5 s during AI Mode.

### Changed
- `esp-wifi-connect` is now vendored under `source/components/` (patched for
  Y-Board netif reuse + config-mode reboot) instead of a remote dependency.
- Replaced the C4 Mode with Fall Detection & Emergency Mode.
- Migrated mbedTLS allocations to PSRAM to prevent TLS handshake failures.
- Increased the ESP system event task stack (2304 → 4096) to prevent a
  stack overflow during Wi-Fi scan.

### Removed
- Robot voice-change (ring modulation) feature.
- Web audio upload endpoint (`/api/voice`).
- USB serial WAV upload protocol (`BEGIN`/`DATA`/`END`/`ABORT`).
- Emergency audio asset (`emergency.pcm`) — its copyright/license could not be
  confirmed, so the emergency mode is now visual-only (LED + OLED animation).
- Fall-detection trigger — the automatic accelerometer fall trigger of the
  emergency mode is removed from the open-source build (the personal build is
  unchanged). Emergency mode is still reachable via the center button / IR.

### Fixed
- AI Mode entry crash caused by running `Application::Initialize()` on the
  8 KB Arduino loop task (moved to a dedicated 16 KB task).
- Wi-Fi provisioning AP netif double-creation (`duplicate key` assert).
- Multi-round AI conversation freeze: `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL`
  reduced from 16384 to 2048 so audio buffers are allocated in PSRAM,
  leaving internal SRAM free (44 KB → 64 KB) and largest free block
  15 KB → 31 KB.

## [0.1.0] - 2026-12-08

Initial release candidate for BYU Y-Board.
