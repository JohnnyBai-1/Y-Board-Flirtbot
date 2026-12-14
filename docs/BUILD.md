# Building from Source

## Toolchain

| Component | Version |
|---|---|
| ESP-IDF | **5.5.x** (tested with 5.5.6) |
| Arduino-ESP32 | 3.3.x |
| Python | 3.13 (used for the build) |

Xiaozhi is pinned to **v2.4.2** — the last release compatible with ESP-IDF 5.x
(v2.5.0 requires IDF 6.0.1).

## Build

1. Install and export ESP-IDF 5.5.x:

   ```bash
   . $IDF_PATH/export.sh
   ```

2. Enter the source directory and build:

   ```bash
   cd source
   idf.py build
   ```

   The first build downloads the managed components from the ESP Component
   Registry (declared in `main/idf_component.yml` and
   `components/xiaozhi_ai/idf_component.yml`).

3. The output is `build/flirting.bin` plus the standard bootloader and
   partition table.

## Flash

```bash
idf.py -p /dev/cu.usbmodemXXXX flash
```

or manually with esptool:

```bash
python -m esptool --chip esp32s3 -p /dev/cu.usbmodemXXXX \
  -b 460800 --before default_reset --after hard_reset \
  write_flash --flash_mode dio --flash_size 8MB \
  0x0 build/bootloader/bootloader.bin \
  0x8000 build/partition_table/partition-table.bin \
  0x10000 build/flirting.bin
```

## Reproducibility

- `sdkconfig` is the full generated config (includes all Y-Board-specific
  memory overrides). Builds are reproducible with the pinned
  `dependencies.lock`.
- Do **not** erase NVS — it holds Wi-Fi credentials and the device UUID.

## Key sdkconfig overrides

| Option | Value | Why |
|---|---|---|
| `CONFIG_BOARD_TYPE_YBOARD` | y | selects the Y-Board board definition |
| `CONFIG_ESP_SYSTEM_EVENT_TASK_STACK_SIZE` | 4096 | avoids Wi-Fi scan stack overflow |
| `CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC` | y | TLS buffers in PSRAM |
| `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL` | 2048 | keeps audio buffers out of internal SRAM (fixes multi-round AI conversation freeze) |
| `CONFIG_WAKE_WORD_DISABLED` | y | no local wake word |
| `CONFIG_USE_AUDIO_PROCESSOR` | n | no AFE/AEC (server-side VAD) |
| `CONFIG_COMPILER_CXX_EXCEPTIONS` | y | required by Xiaozhi |
| `CONFIG_COMPILER_CXX_RTTI` | y | required by Xiaozhi |
