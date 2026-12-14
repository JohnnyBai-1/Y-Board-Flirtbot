#ifndef _BOARD_CONFIG_H_
#define _BOARD_CONFIG_H_

#include <driver/gpio.h>

// BYU Y-Board v4 (Cowbot and His Horse / FlirtBot)
// ESP32-S3-WROOM-1 N8R2: 8 MB flash, 2 MB QUAD PSRAM
// Audio: PDM microphone (no codec chip) + I2S speaker
//   - PDM mic CLK  = GPIO41
//   - PDM mic DATA = GPIO40
//   - I2S spk BCLK = GPIO21
//   - I2S spk WS   = GPIO47
//   - I2S spk DOUT = GPIO14

#define AUDIO_INPUT_SAMPLE_RATE  16000
#define AUDIO_OUTPUT_SAMPLE_RATE 24000

#define AUDIO_I2S_MIC_GPIO_SCK  GPIO_NUM_41
#define AUDIO_I2S_MIC_GPIO_DIN  GPIO_NUM_40
#define AUDIO_I2S_SPK_GPIO_DOUT GPIO_NUM_14
#define AUDIO_I2S_SPK_GPIO_BCLK GPIO_NUM_21
#define AUDIO_I2S_SPK_GPIO_LRCK GPIO_NUM_47

// Minimal prototype: no codec-chip LED / no display / no volume buttons.
// Push-to-talk is on the BOOT button (GPIO0); long-press enters Wi-Fi config.
#define BUILTIN_LED_GPIO        GPIO_NUM_NC
#define BOOT_BUTTON_GPIO        GPIO_NUM_0
#define TOUCH_BUTTON_GPIO       GPIO_NUM_NC
#define VOLUME_UP_BUTTON_GPIO   GPIO_NUM_NC
#define VOLUME_DOWN_BUTTON_GPIO GPIO_NUM_NC
#define RESET_NVS_BUTTON_GPIO     GPIO_NUM_NC
#define RESET_FACTORY_BUTTON_GPIO GPIO_NUM_NC

#endif // _BOARD_CONFIG_H_
