#include "wifi_board.h"
#include "codecs/no_audio_codec.h"
#include "application.h"
#include "button.h"
#include "config.h"
#include <esp_log.h>
#include <memory>

#define TAG "YBoard"

// Integrated FlirtBot Y-Board.
// The center button (MCP23017 GPB2) is owned by FlirtBot's buttonTask; the
// AI Mode adapter routes it to Application::StartListening/StopListening.
// Do NOT re-initialize the MCP23017 here (I2C1 is already used by FlirtBot).
class YBoard : public WifiBoard {
private:
    Button boot_button_;
    std::unique_ptr<NoAudioCodecSimplexPdm> audio_codec_;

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
        if (!audio_codec_) {
            audio_codec_ = std::make_unique<NoAudioCodecSimplexPdm>(
                AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
                AUDIO_I2S_SPK_GPIO_BCLK, AUDIO_I2S_SPK_GPIO_LRCK, AUDIO_I2S_SPK_GPIO_DOUT,
                AUDIO_I2S_MIC_GPIO_SCK, AUDIO_I2S_MIC_GPIO_DIN);
        }
        return audio_codec_.get();
    }

    virtual void ResetAudioCodec() override {
        audio_codec_.reset();
    }
};

DECLARE_BOARD(YBoard);
