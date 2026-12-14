# Hardware verification and stable-release gate

Version **v1.0.0** was promoted after the project owner confirmed stable
physical-board operation. Keep this procedure as the regression and release
checklist for future firmware changes.

## 1. Public firmware installation

1. Record the SHA-256 of the connected board's original flash and keep the
   backup available for rollback.
2. Flash the public merged image through the deployed web installer:
   https://johnnybai-1.github.io/Y-Board-Flirtbot/web-flash/
3. Confirm the installer finishes and the board restarts without holding
   BOOT/RESET.
4. Capture serial at 115200 baud. Confirm one boot, the FlirtBot startup
   banner, the phone-control AP/server, the OLED display, and the RGB ring.
5. Check that pre-existing NVS credentials and device identity were retained.

## 2. AI Mode regression — at least 10 complete cycles

For every cycle, enter and leave AI Mode by holding the center button for at
least 1.5 seconds.

Before entering AI Mode, exercise the FlirtBot OLED face, RGB output, phrase
playback, knob volume, rotary selection, phone-control page, and emergency
mode. Then verify:

1. Entry logs release of both FlirtBot I2S channels and report
   "xiaozhi Application initialized".
2. Activation completes and AutoStop conversation starts.
3. Speech input reaches the agent, audio plays, and a second round starts
   without pressing the center button.
4. Exit logs "Application run loop stopped", stops the input, output, and Opus
   tasks, and does not report a timeout.
5. FlirtBot recreates both I2S channels and logs "FlirtBot AP started",
   "Phone server started", and "I2S speaker initialized", with no
   "Failed to restore FlirtBot" message.
6. OLED, RGB, knob volume, phrase playback, phone control, and emergency mode
   work again before the next cycle.

The serial log should contain equal enter/exit counts, with no crash, watchdog,
assert, backtrace, or restore failure.

## 3. Long-term memory and network stability

1. Enter AI Mode and start the continuous conversation.
2. Run this command from the repository root:

    python3 tools/verify_release_soak.py capture \
      --port /dev/cu.usbmodemXXXX --hours 24 \
      --output artifacts/soak-24h.log

3. Exercise at least one conversation every hour and one Wi-Fi disconnect /
   reconnect.
4. After 24 hours, analyze the capture:

    python3 tools/verify_release_soak.py analyze artifacts/soak-24h.log \
      --json-output artifacts/soak-24h.json

5. Record the minimum internal SRAM, largest internal block, DMA heap, PSRAM,
   stack high-water mark, and the difference between the first and last
   deciles. Any sustained downward step, fatal line, watchdog, long shutdown,
   restore failure, or unexpected reboot blocks the next stable release.

## 4. Stable release

Promote only the exact image that passed regression. Update the manifest,
version identifiers, regenerate both firmware images and SHA256SUMS.txt, rerun
the checksum check, attach the verification report, then tag and publish the
non-prerelease GitHub Release.
