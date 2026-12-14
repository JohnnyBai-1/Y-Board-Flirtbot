# Security Policy

## Reporting a Vulnerability

Please do **not** open a public issue for security vulnerabilities. Instead,
report them privately to the maintainer (Johnny Bai). Include:

- A description of the issue.
- The affected firmware version.
- Steps to reproduce (if known).

## Privacy model

Y-Board-Flirtbot does **not** store any personal Wi-Fi credentials or device
activation tokens in this repository. At runtime:

- Wi-Fi credentials and the Xiaozhi device UUID are stored in the ESP32 NVS
  partition on the device itself, never in source code or binaries committed
  here.
- The FlirtBot SoftAP password (`FlirtBot2026!`) is a shared default for the
  device's own phone-control hotspot, not a personal credential.

## Flashing warning

Flashing the provided firmware writes to the factory app partition. It does
**not** erase NVS, so a device that was already activated keeps its UUID and
Wi-Fi credentials. If you use a full `erase_flash`, the device identity is lost
and you must re-activate it with your own Xiaozhi account.
