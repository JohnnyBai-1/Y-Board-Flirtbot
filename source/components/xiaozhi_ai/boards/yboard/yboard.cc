#include "wifi_board.h"
#include "codecs/no_audio_codec.h"
#include "application.h"
#include "button.h"
#include "config.h"
#include <esp_log.h>

#define TAG "YBoard"

// Integrated FlirtBot Y-Board.
// The center button (MCP23017 GPB2) is owned by FlirtBot's buttonTask; the
// AI Mode adapter routes it to Application::StartListening/StopListening.
// Do NOT re-initialize the MCP23017 here (I2C1 is already used by FlirtBot).
class YBoard : public WifiBoard {
private:
    Button boot_button_;

    void InitializeButtons() {
        // BOOT (GPIO0): only a long press (1.5s) enters Wi-Fi provisioning.
        boot_button_.OnLongPress([this]() {
            EnterWifiConfigMode();
        });
    }

public:
    YBoard() : boot_button_(BOOT_BUTTON_GPIO) {
        InitializeButtons();
    }

    virtual AudioCodec* GetAudioCodec() override {
        static NoAudioCodecSimplexPdm audio_codec(
            AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
            AUDIO_I2S_SPK_GPIO_BCLK, AUDIO_I2S_SPK_GPIO_LRCK, AUDIO_I2S_SPK_GPIO_DOUT,
            AUDIO_I2S_MIC_GPIO_SCK, AUDIO_I2S_MIC_GPIO_DIN);
        return &audio_codec;
    }
};

DECLARE_BOARD(YBoard);
