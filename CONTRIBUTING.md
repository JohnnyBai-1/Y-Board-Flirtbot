# Contributing

Thanks for your interest in contributing to Y-Board-Flirtbot.

## How to contribute

1. **Report issues** — Open a GitHub issue with a clear title, a description of
   the problem, the Y-Board hardware revision, and the firmware version.
2. **Propose changes** — Fork the repository, create a feature branch, and open
   a pull request. Keep changes focused and minimal.
3. **Test on hardware** — Any change touching audio, Wi-Fi, or the state machine
   must be flashed and verified on a real Y-Board before the PR is merged.

## Build

See `docs/BUILD.md` for the full build and flash instructions (ESP-IDF 5.5.x +
Arduino-ESP32 3.3.x).

## Style

- Follow the existing code style in each file (the FlirtBot feature code uses
  Arduino conventions; the `xiaozhi_ai` component keeps its upstream style).
- Do not reformat vendored third-party code.

## License

By contributing you agree that your contributions are licensed under the MIT
License (see `LICENSE`).
