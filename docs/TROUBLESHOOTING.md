# Troubleshooting

## AI Mode doesn't enter (long-press center button)

- The long press must be held **1.5 s**. A short press triggers emergency mode
  (or toggles conversation inside AI Mode).
- Check the serial log (115200 baud). Look for `enterAiMode` and
  `run task create OK`.

## AI connects but doesn't speak

- Confirm the device is **activated** (see README → AI Account Activation).
- Confirm the OLED shows `LISTENING` and serial shows `Session ID: ...`.
- Confirm the speaker volume is not muted (knob long-press → volume mode).

## Conversation stops after a while

- The Xiaozhi cloud may end a session with a `goodbye`. This is normal.
  Press the center button (short) to start a new session.

## Wi-Fi hotspot "Xiaozhi-XXXX" doesn't appear

- The hotspot only appears after you long-press the **BOOT (GPIO0)** button
  while in AI Mode.
- If Wi-Fi is already configured, the device connects directly and skips the
  hotspot — that's expected.

## Device won't reconnect after changing Wi-Fi

- Re-enter AI Mode, then long-press BOOT to open the captive portal and re-enter
  credentials.

## Crash / reboot

- Capture the serial backtrace and decode it with the matching ELF:
  ```bash
  xtensa-esp32s3-elf-addr2line -e build/flirting.elf -f -C -p <addr>
  ```
- Report the backtrace in a GitHub issue with the Y-Board revision and
  firmware version.

## Serial port not found

- On macOS the device typically appears as `/dev/cu.usbmodemXXXX`. If the
  number changed, the device re-enumerated — re-scan with `ls /dev/cu.*`.

## "Partition nearly full" build warning

- The current app is about 2.85 MB in a 6 MB factory partition, leaving about 55% free. Large new
  features may need the code trimmed.
