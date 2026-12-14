# Y-Board-Flirtbot — Release Preparation Report

Prepared 2026-12-09, updated 2026-12-14. Status: **hardware verification candidate** (v0.1.0-beta.3).

## Published links

- **Repository:** https://github.com/JohnnyBai-1/Y-Board-Flirtbot
- **Web installer:** https://johnnybai-1.github.io/Y-Board-Flirtbot/web-flash/
- **Release:** https://github.com/JohnnyBai-1/Y-Board-Flirtbot/releases/tag/v0.1.0-beta.3
- **Demo videos:**
  - Real-time AI conversation: https://www.youtube.com/watch?v=pS0ONQnJiJw&t=125s
  - FlirtBot non-real-time features: https://www.youtube.com/watch?v=hmQWY1yGB-U&t=2s

Verification gate: [HARDWARE_VERIFICATION.md](HARDWARE_VERIFICATION.md).

## Version & author

- **Project:** Y-Board-Flirtbot — an independent, general-purpose AI voice assistant
  for the Y-Board, developed on top of FlirtBot + Xiaozhi ESP32.
- **Author:** Johnny Bai (contact: https://github.com/JohnnyBai-1)
- **License:** MIT (original code)
- **Version:** v0.1.0-beta.3

## Directory

The release tree root (this repository).

## Changes for the open-source build (personal build unchanged)

- Emergency audio (`emergency.pcm`) removed — emergency mode is visual-only.
- Fall-detection trigger removed — emergency mode is no longer triggered by the
  accelerometer (still reachable via center button / IR).
- Bilingual (EN/ZH) quick-start and web-flash guide added.

## Verification

- **Independent compilation: PASSED.** `idf.py build` completes with zero
  errors. App image **2.85 MB** (55 % of the 6 MB partition free).
- **Stability fix included (2026-12-14):** `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL`
  synced to `2048` (verified in `build/config/sdkconfig.h`), release firmware
  rebuilt, merged image regenerated, `firmware/SHA256SUMS.txt` updated.
- **Web one-click flashing: prepared** (`web-flash/` with manifest + installer +
  merged image for ESP Web Tools on GitHub Pages).
- **Privacy: clean.** No Wi-Fi credentials, device UUID, tokens, API keys,
  personal accounts, or absolute local paths in the release tree.
- **License: compliant.** All third-party components are MIT / BSD / Apache 2.0
  / LGPL (see `THIRD_PARTY_NOTICES.md`).

- **Release assets:** `y-board-flirtbot.bin`, `y-board-flirtbot-merged.bin`, and
  `SHA256SUMS.txt` published on GitHub Releases; local hashes match the web
  installer target.
- **Repository metadata:** description, homepage, and discovery topics set to
  point at the project documentation and live web installer.
- **Hardware installation verification:** **PENDING.** The beta.3 merged image
  includes lifecycle fixes for AI Mode exit and repeated entry. It has passed a
  clean build and image/checksum validation, but still requires physical-board
  regression and soak testing before promotion to v0.1.0 stable.

## Critical known issue — RESOLVED

The Wi-Fi provisioning component (`esp-wifi-connect`) was **vendored** into
`source/components/esp-wifi-connect` (with the three Y-Board patches: STA/AP
netif reuse + config-mode reboot) and removed from `idf_component.yml`. A
clean build now uses the patched local component instead of downloading the
unpatched registry version. Rebuild verified — `dependencies.lock` no longer
references `esp-wifi-connect`.

## Items requiring user confirmation — all resolved

1. ~~Confirm the fall-trigger + emergency-audio removal is acceptable.~~
   Confirmed 2026-12-14.
2. ~~GitHub profile URL.~~ Set to https://github.com/JohnnyBai-1 (2026-12-14).
3. ~~Add a demo video link.~~ Added 2026-12-14 (real-time AI chat + FlirtBot
   non-real-time features).
4. ~~Authorize creating the public GitHub repository, pushing, and enabling
   GitHub Pages for `web-flash/`.~~ Published 2026-12-14 to
   https://github.com/JohnnyBai-1/Y-Board-Flirtbot with GitHub Pages live.
