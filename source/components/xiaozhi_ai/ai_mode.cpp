#include "ai_mode.h"
#include "application.h"
#include "board.h"
#include "audio_codec.h"
#include "device_state.h"
#include <wifi_manager.h>
#include <atomic>
#include <esp_log.h>
#include <esp_heap_caps.h>
#include <driver/i2s_std.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#define TAG "AiMode"

// FlirtBot globals/functions defined in main.cpp (linked at final link stage).
extern i2s_chan_handle_t speakerChannel;
extern i2s_chan_handle_t microphoneChannel;
bool setupSpeaker();
bool setupMicrophone();
void stopAudio();
void startFlirtBotAp();
void stopFlirtBotAp();
void startPhoneServer();
void stopPhoneServer();

static std::atomic<bool> s_aiModeActive{false};
static TaskHandle_t s_aiRunTaskHandle = nullptr;

static void logMem(const char* label) {
    ESP_LOGI(TAG, "[mem %s] int=%u largest=%u dma=%u | psram=%u largest=%u | hwm=%u",
        label,
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM),
        (unsigned)uxTaskGetStackHighWaterMark(nullptr));
}

// Periodic heap sampler: captures the memory trend across conversation rounds
// so a leak/fragmentation can be attributed to a specific phase.
static TaskHandle_t s_aiMemMonitorHandle = nullptr;
static void aiMemMonitorTask(void*) {
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(5000));
        if (s_aiModeActive.load()) logMem("monitor");
    }
}

// Auto-start: once activation completes (state reaches Idle), enter the native
// AutoStop conversation exactly once, so the user only long-presses to enter.
static TaskHandle_t s_autoStartHandle = nullptr;
static std::atomic<bool> s_autoStartDone{false};
static void aiAutoStartTask(void*) {
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(200));
        if (!s_aiModeActive.load() || s_autoStartDone.load()) continue;
        if (Application::GetInstance().GetDeviceState() == kDeviceStateIdle) {
            s_autoStartDone.store(true);
            Application::GetInstance().ToggleChatState();
            ESP_LOGI(TAG, "auto-started continuous conversation (AutoStop)");
        }
    }
}

static void aiRunTask(void*) {
    ESP_LOGI(TAG, "AI run task started");
    // Initialize() does heavy work (audio service, MCP tools, network). Run it on
    // this dedicated task instead of FlirtBot's 8KB loopTask, whose stack already
    // carries the main-loop depth and overflows during xiaozhi init.
    logMem("before Initialize");
    Application::GetInstance().Initialize();
    logMem("after Initialize");
    ESP_LOGI(TAG, "xiaozhi Application initialized");
    Application::GetInstance().Run();
    ESP_LOGI(TAG, "AI run task exited");
    s_aiRunTaskHandle = nullptr;
    vTaskDelete(nullptr);
}

bool enterAiMode() {
    if (s_aiModeActive.exchange(true)) return false;
    ESP_LOGI(TAG, "enterAiMode: stopping FlirtBot audio");
    stopAudio();
    // Give the audio task time to process the stop command and release I2S
    // before deleting the channels (avoids use-after-free in the audio task).
    vTaskDelay(pdMS_TO_TICKS(120));
    if (speakerChannel) {
        i2s_channel_disable(speakerChannel);
        i2s_del_channel(speakerChannel);
        speakerChannel = nullptr;
        ESP_LOGI(TAG, "released speaker I2S");
    }
    if (microphoneChannel) {
        i2s_channel_disable(microphoneChannel);
        i2s_del_channel(microphoneChannel);
        microphoneChannel = nullptr;
        ESP_LOGI(TAG, "released microphone I2S");
    }
    // Free FlirtBot's web server and SoftAP so AI Mode owns the memory and the
    // WiFi radio (STA-only). Restored on exit.
    stopPhoneServer();
    stopFlirtBotAp();
    logMem("after FlirtBot isolation");
    ESP_LOGI(TAG, "starting AI run task");
    logMem("before aiRun create");
    if (s_aiMemMonitorHandle == nullptr)
        xTaskCreatePinnedToCore(aiMemMonitorTask, "aiMemMon", 3072, nullptr, 1, &s_aiMemMonitorHandle, 0);
    s_autoStartDone.store(false);
    if (s_autoStartHandle == nullptr)
        xTaskCreatePinnedToCore(aiAutoStartTask, "aiAutoStart", 3072, nullptr, 2, &s_autoStartHandle, 0);
    bool ok = xTaskCreatePinnedToCore(aiRunTask, "aiRun", 16384, nullptr, 3, &s_aiRunTaskHandle, 1) == pdPASS;
    ESP_LOGI(TAG, "run task create %s", ok ? "OK" : "FAILED");
    if (!ok) {
        s_aiModeActive.store(false);
        startFlirtBotAp();
        startPhoneServer();
        setupSpeaker();
        setupMicrophone();
    }
    return ok;
}

void exitAiMode() {
    if (!s_aiModeActive.exchange(false)) return;
    ESP_LOGI(TAG, "exitAiMode: stopping AI");
    if (s_aiMemMonitorHandle) {
        vTaskDelete(s_aiMemMonitorHandle);
        s_aiMemMonitorHandle = nullptr;
    }
    if (s_autoStartHandle) {
        vTaskDelete(s_autoStartHandle);
        s_autoStartHandle = nullptr;
    }
    // Stop the application main loop and release protocol, codec tasks, Opus
    // handles, timers and I2S channels before FlirtBot takes the hardware back.
    Application::GetInstance().Shutdown();
    // Stop the STA so the next AI-mode entry re-runs StartStation cleanly, then
    // restore FlirtBot's SoftAP + web server.
    WifiManager::GetInstance().StopStation();
    startFlirtBotAp();
    startPhoneServer();
    logMem("after FlirtBot restore");
    ESP_LOGI(TAG, "re-initializing FlirtBot audio");
    if (!setupSpeaker()) {
        ESP_LOGE(TAG, "Failed to restore FlirtBot speaker");
    }
    if (!setupMicrophone()) {
        ESP_LOGE(TAG, "Failed to restore FlirtBot microphone");
    }
}

void aiToggleListening() {
    // ToggleChatState drives the native AutoStop conversation (server-side VAD):
    // idle→auto-listen, listening→close, speaking→abort. No per-round button.
    Application::GetInstance().ToggleChatState();
}

bool isAiModeActive() {
    return s_aiModeActive.load();
}

void setAiVolume(int volume) {
    if (!s_aiModeActive.load()) return;
    auto codec = Board::GetInstance().GetAudioCodec();
    if (codec) codec->SetOutputVolume(volume < 0 ? 0 : (volume > 100 ? 100 : volume));
}

bool isAiSpeaking() {
    if (!s_aiModeActive.load()) return false;
    return Application::GetInstance().GetDeviceState() == kDeviceStateSpeaking;
}

int aiGetDeviceState() {
    if (!s_aiModeActive.load()) return (int)kDeviceStateUnknown;
    return (int)Application::GetInstance().GetDeviceState();
}

std::atomic<int> g_ai_audio_level{0};

int aiGetAudioLevel() {
    return g_ai_audio_level.load();
}
