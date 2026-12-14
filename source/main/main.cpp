#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#include "driver/i2s_std.h"
#include "driver/i2s_pdm.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <ctype.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <atomic>
#include "esp_timer.h"
#include <Preferences.h>
#include "driver/gpio.h"
#include <vector>
#include <algorithm>
#include "button_input.h"
#include "c4_trigger.h"
#include "c4_display.h"
#include "ai_mode.h"

// ==============================================
// FlirtBot v1.0.0 - ESP32-S3 Y-Board
// 包含：C4触发、数字键点播、下键停止、防连按崩溃
// ==============================================

void recoverAllPhraseVoices();
void adjustVolume(int direction);
static const char *TAG = "FlirtBot";

// ---------------- HARDWARE ----------------
constexpr int OLED_SDA = 2;
constexpr int OLED_SCL = 1;
constexpr uint8_t OLED_ADDR = 0x3C;
constexpr uint8_t ACC_ADDR = 0x19;
constexpr int MCP_SDA = 18;
constexpr int MCP_SCL = 17;
constexpr uint8_t MCP_ADDR = 0x20;
constexpr uint8_t BUTTON_A_PIN = 7;
constexpr uint8_t BUTTON_B_PIN = 8;
constexpr uint8_t BUTTON_C_PIN = 9;
constexpr uint8_t KNOB_BUTTON_PIN = 6;
constexpr int ENC_A = 37;
constexpr int ENC_B = 38;
constexpr int SD_CS = 10;
constexpr int SD_MOSI = 11;
constexpr int SD_MISO = 13;
constexpr int SD_SCK = 12;
constexpr int SPK_DATA = 14;
constexpr int SPK_BCLK = 21;
constexpr int SPK_WS = 47;

Adafruit_SSD1306 display(128, 64, &Wire, -1);

// ---------------- STATES ----------------
enum BotMode { GREETING, FLIRTING };
enum Language { ENGLISH, CHINESE };

BotMode mode = GREETING;
Language language = ENGLISH;

struct Phrase {
    char en[241];
    char zh[721];
    char pinyin[241];
};

Phrase greetings[] = {
    {"Hello I'm FlirtBot", "你好呀！", "Ni hao ya!"},
    {"How are you?", "你好吗？", "Ni hao ma?"},
    {"Nice to see you!", "很高兴见到你！", "Hen gao xing!"},
    {"Have a great day!", "祝你今天愉快！", "Zhu ni kai xin!"},
    {"Good to see you!", "见到你真好！", "Jian dao ni!"},
    {"How's your day?", "今天过得怎样？", "Jin tian ru he?"}
};

Phrase flirts[] = {
    {"You're so cute!", "你好可爱！", "Ni hao ke ai!"},
    {"Hey cutie, are you single?", "妹妹，你单身吗？", "Mei mei, ni dan shen ma?"},
    {"Wanna fall in love, cutie?", "谈爱吗妹妹？", "Tan ai ma, mei mei?"},
    {"Give me your number.", "给我你的号码。", "Gei wo ni de hao ma."}
};

struct Entry { uint32_t id; Phrase text; };
std::vector<Entry> phrases[2];
constexpr size_t MAX_PHRASES = 32;
uint32_t libraryRevision = 0, nextPhraseId = 11;
bool libraryWritable = false;
static const Phrase emptyPhrase = {"No phrases - add on phone", "暂无台词", "Qing tian jia tai ci"};

static void voicePath(uint32_t id, int lang, char *dest, size_t capacity) {
    if (id <= 10) snprintf(dest, capacity, "/%s_%s_%02lu.wav",
        id <= 6 ? "greeting" : "flirt", lang == 0 ? "en" : "zh",
        (unsigned long)(id <= 6 ? id : id - 6));
    else snprintf(dest, capacity, "/fb_%lu_%s.wav", (unsigned long)id, lang == 0 ? "en" : "zh");
}

int messageIndex = 0;

// ---------------- ENCODER ----------------
uint8_t previousEncoderState = 0;
int encoderSteps = 0;
const int8_t encoderTable[16] = { 0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0 };

// ---------------- BUTTONS ----------------
bool buttonsReady = false;
ButtonState buttonStates[5];
constexpr uint8_t BUTTON_PINS[] = {BUTTON_A_PIN, BUTTON_B_PIN, BUTTON_C_PIN, KNOB_BUTTON_PIN, 10};
struct ButtonEvent { uint8_t index; uint32_t at; uint32_t generation; };
QueueHandle_t buttonQueue = nullptr;
std::atomic<uint32_t> buttonBGeneration(0);
std::atomic<bool> buttonBHeld(false);
std::atomic<uint32_t> buttonReadErrors(0), buttonQueueDrops(0), buttonMaxGap(0);
std::atomic<uint32_t> recordingButtonGeneration(0);
std::atomic<uint32_t> centerPressAt(0);
std::atomic<bool> centerPressPending(false);
std::atomic<uint32_t> knobPressAt(0);
std::atomic<bool> knobPressPending(false);
bool volumeModeActive = false;
uint32_t volumeModeLastChange = 0;

// ---------------- ACCELEROMETER ----------------
bool accelerometerReady = false;
bool havePreviousSample = false;

int16_t prevX = 0, prevY = 0, prevZ = 0;
unsigned long lastAccelRead = 0;
constexpr int SHAKE_THRESHOLD = 1600;
constexpr int SHAKE_RELEASE_THRESHOLD = 450;
constexpr unsigned long DOUBLE_SHAKE_WINDOW = 1300;
constexpr unsigned long ACC_SAMPLE_MS = 25;

enum ShakeState { WAIT_FIRST, WAIT_RELEASE, WAIT_SECOND };
ShakeState shakeState = WAIT_FIRST;
unsigned long firstShakeTime = 0;

// ---------------- ANIMATION ----------------
bool blinking = false;
unsigned long lastBlink = 0;
unsigned long blinkStarted = 0;
unsigned long expressionStarted = 0;

// ---------------- AUDIO ----------------
bool sdReady = false;
bool speakerReady = false;
i2s_chan_handle_t speakerChannel = nullptr;

struct AudioCommand {
    char filename[64];
    bool stop;
    bool c4;
    uint32_t countdownGeneration;
};

QueueHandle_t audioQueue = nullptr;
std::atomic<uint32_t> c4Pulses(0), c4StartedAt(0);
std::atomic<bool> c4Active(false), c4ReturnGreeting(false);

void requestC4() {
    if (!speakerReady || !audioQueue) return;
    AudioCommand cmd = {};
    cmd.c4 = true;
    xQueueOverwrite(audioQueue, &cmd);
}

// ---------------- IR REMOTE ----------------
constexpr int C4_IR_RX_PIN = 36;
constexpr uint8_t IR_FRAME_INTERVALS = 66;
static portMUX_TYPE irMutex = portMUX_INITIALIZER_UNLOCKED;
static volatile uint16_t irDurations[IR_FRAME_INTERVALS] = {};
static volatile uint8_t irCount = 0;
static volatile bool irFrameReady = false;
static volatile uint32_t irLastEdgeUs = 0;

static std::atomic<uint32_t> irLearnedRaw(0);
static std::atomic<bool> irLearnArmed(false);
static std::atomic<uint32_t> irCandidateRaw(0);

// ==========================================
// 红外遥控按键值定义
// ==========================================
const uint32_t IR_KEY_C4   = 0xBF40FF00UL; // OK 键 (C4 触发)
const uint32_t IR_KEY_STOP = 0xEA15FF00UL; // 下键 (停止所有语音)

const uint32_t IR_KEY_1 = 0xE916FF00UL; 
const uint32_t IR_KEY_2 = 0xE619FF00UL; 
const uint32_t IR_KEY_3 = 0xF20DFF00UL; 
const uint32_t IR_KEY_4 = 0xF30CFF00UL; 
const uint32_t IR_KEY_5 = 0xE718FF00UL; 
const uint32_t IR_KEY_6 = 0xA15EFF00UL; 
const uint32_t IR_KEY_7 = 0xE31CFF00UL; 
const uint32_t IR_KEY_8 = 0xA55AFF00UL; 
const uint32_t IR_KEY_9 = 0xAD52FF00UL; 
const uint32_t IR_KEY_0 = 0xBD42FF00UL; 

std::atomic<int> irPlayIndex(-1);
std::atomic<uint32_t> irStopAudioPulse(0);

static Preferences irPreferences;

void IRAM_ATTR c4IRIsr() {
    const uint32_t now = micros();
    portENTER_CRITICAL_ISR(&irMutex);
    const uint32_t elapsed = now - irLastEdgeUs;
    irLastEdgeUs = now;
    if (elapsed > 15000 || elapsed == 0) {
        irCount = 0;
        irFrameReady = false;
    } else if (!irFrameReady && irCount < IR_FRAME_INTERVALS) {
        irDurations[irCount] = (uint16_t)(elapsed > 65535 ? 65535 : elapsed);
        irCount = irCount + 1;
        if (irCount == IR_FRAME_INTERVALS) irFrameReady = true;
    }
    portEXIT_CRITICAL_ISR(&irMutex);
}

static bool irNear(uint16_t value, uint16_t lo, uint16_t hi) {
    return value >= lo && value <= hi;
}

static bool decodeNEC(const uint16_t *durations, uint32_t &raw) {
    if (!irNear(durations[0], 7500, 10500) || !irNear(durations[1], 3200, 5800)) return false;
    uint32_t bits = 0;
    for (int i = 0; i < 32; ++i) {
        const uint16_t mark = durations[2 + 2*i];
        const uint16_t space = durations[3 + 2*i];
        if (!irNear(mark, 300, 900)) return false;
        if (irNear(space, 1100, 2100)) bits |= (uint32_t(1) << i);
        else if (!irNear(space, 300, 950)) return false;
    }
    const uint8_t cmd = (bits >> 16) & 0xFF;
    const uint8_t inverted = (bits >> 24) & 0xFF;
    if ((cmd ^ inverted) != 0xFF) return false;
    raw = bits;
    return true;
}

void c4IRTask(void *) {
    uint32_t lastAccepted = 0;
    for (;;) {
        uint16_t intervals[IR_FRAME_INTERVALS];
        bool available = false;
        portENTER_CRITICAL(&irMutex);
        if (irFrameReady) {
            for (int i=0; i<IR_FRAME_INTERVALS; ++i) intervals[i] = irDurations[i];
            irFrameReady = false;
            irCount = 0;
            available = true;
        }
        portEXIT_CRITICAL(&irMutex);
        
        if (available) {
            uint32_t raw;
            if (decodeNEC(intervals, raw)) {
                if (millis() - lastAccepted >= 300) {
                    lastAccepted = millis();
                    
                    ESP_LOGI("C4_IR", "NEC raw=0x%08lX", (unsigned long)raw);
                    printf("IR PRESSED: 0x%08lX\n", (unsigned long)raw);

                    if (raw == IR_KEY_C4) {
                        ++c4Pulses;
                    }
                    else if (raw == IR_KEY_1) { irPlayIndex.store(0); printf("MATCHED KEY 1\n"); }
                    else if (raw == IR_KEY_2) { irPlayIndex.store(1); printf("MATCHED KEY 2\n"); }
                    else if (raw == IR_KEY_3) { irPlayIndex.store(2); printf("MATCHED KEY 3\n"); }
                    else if (raw == IR_KEY_4) { irPlayIndex.store(3); printf("MATCHED KEY 4\n"); }
                    else if (raw == IR_KEY_5) { irPlayIndex.store(4); printf("MATCHED KEY 5\n"); }
                    else if (raw == IR_KEY_6) { irPlayIndex.store(5); printf("MATCHED KEY 6\n"); }
                    else if (raw == IR_KEY_7) { irPlayIndex.store(6); printf("MATCHED KEY 7\n"); }
                    else if (raw == IR_KEY_8) { irPlayIndex.store(7); printf("MATCHED KEY 8\n"); }
                    else if (raw == IR_KEY_9) { irPlayIndex.store(8); printf("MATCHED KEY 9\n"); }
                    else if (raw == IR_KEY_0) { irPlayIndex.store(9); printf("MATCHED KEY 0\n"); }
                    else if (raw == IR_KEY_STOP) {
                        ++irStopAudioPulse;
                        printf("MATCHED KEY STOP\n");
                    }
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(4));
    }
}

std::atomic<bool> audioPlaying(false);
std::atomic<int> audioStatus(0);
std::atomic<uint32_t> countdownGeneration(1);
std::atomic<bool> countdownAudioPending(false);
std::atomic<int64_t> countdownFinishedAt(0);
std::atomic<int> countdownPlaybackError(0);
static void cancelCountdownAudio();
static bool stopCountdownRinging();
extern SemaphoreHandle_t controlMutex;

struct CountdownPlaybackGuard {
    uint32_t generation;
    explicit CountdownPlaybackGuard(uint32_t g):generation(g){}
    ~CountdownPlaybackGuard(){
        if(!generation)return;
        xSemaphoreTake(controlMutex,portMAX_DELAY);
        if(generation==countdownGeneration.load()){
            countdownPlaybackError.store(audioStatus.load()>=2?audioStatus.load():0);
            countdownFinishedAt.store(esp_timer_get_time());
            countdownAudioPending.store(false);
        }
        xSemaphoreGive(controlMutex);
    }
};

SemaphoreHandle_t sdMutex = nullptr;
std::atomic<int> speakerVolume(100);
Preferences volumePreferences;
std::atomic<bool> recordingBusy(false), recordingHeld(false);
std::atomic<int> recordingStatus(0);
std::atomic<uint32_t> recordingBytes(0);
bool microphoneReady = false;
i2s_chan_handle_t microphoneChannel = nullptr;
TaskHandle_t recordingTaskHandle = nullptr;
char lastRecording[64] = {};
char recordingTarget[64] = {};
constexpr uint32_t RECORD_WAV_HEADER_SIZE = 52;
constexpr uint32_t RECORD_RATE = 16000;
constexpr uint32_t MAX_RECORD_BYTES = RECORD_RATE * 2 * 60;
bool startRecording();
void stopRecording() { recordingHeld.store(false); }

void makePhraseFilename(char *dest, size_t capacity) {
    if (phrases[mode].empty()) { dest[0]=0; return; }
    voicePath(phrases[mode][messageIndex].id, language, dest, capacity);
}

struct SDGuard {
    SDGuard() { xSemaphoreTake(sdMutex, portMAX_DELAY); }
    ~SDGuard() { xSemaphoreGive(sdMutex); }
};

// ==============================================
// PHRASE / MODE OPERATIONS
// ==============================================
const Phrase &currentPhrase() {
    return phrases[mode].empty() ? emptyPhrase : phrases[mode][messageIndex].text;
}
int currentCount() { return phrases[mode].size(); }

void stopAudio() {
    cancelCountdownAudio();
    if (!audioQueue) return;
    AudioCommand cmd = {};
    cmd.stop = true;
    xQueueOverwrite(audioQueue, &cmd);
}

void changeMessage(int direction) {
    if (recordingBusy.load()) return;
    stopAudio();
    const int count = currentCount();
    if (!count) return;
    messageIndex = (messageIndex + direction + count) % count;
    expressionStarted = millis();
    ESP_LOGI(TAG, "Phrase %d: %s", messageIndex + 1, currentPhrase().en);
}

void switchMode() {
    if (recordingBusy.load()) return;
    stopAudio();
    mode = mode == GREETING ? FLIRTING : GREETING;
    messageIndex = 0;
    expressionStarted = millis();
    ESP_LOGI(TAG, "Mode: %s", mode == GREETING ? "GREETING" : "FLIRTING");
}

void toggleLanguage() {
    if (recordingBusy.load()) return;
    stopAudio();
    language = language == ENGLISH ? CHINESE : ENGLISH;
    expressionStarted = millis();
    ESP_LOGI(TAG, "Language: %s", language == ENGLISH ? "EN" : "ZH");
}

// ==============================================
// ROTARY ENCODER
// ==============================================
void readEncoder() {
    uint8_t current = (digitalRead(ENC_A) << 1) | digitalRead(ENC_B);
    uint8_t transition = (previousEncoderState << 2) | current;
    previousEncoderState = current;
    encoderSteps += encoderTable[transition];
    if (volumeModeActive) {
        if (encoderSteps >= 4) { encoderSteps = 0; adjustVolume(1); }
        else if (encoderSteps <= -4) { encoderSteps = 0; adjustVolume(-1); }
    } else {
        if (encoderSteps >= 4) { encoderSteps = 0; changeMessage(1); }
        else if (encoderSteps <= -4) { encoderSteps = 0; changeMessage(-1); }
    }
}

void adjustVolume(int direction) {
    int v = (int)speakerVolume.load() + direction * 5;
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    speakerVolume.store(v);
    if (volumePreferences.begin("flirtbot", false)) {
        volumePreferences.putUInt("volume", (uint32_t)v);
        volumePreferences.end();
    }
    setAiVolume(v);
    volumeModeLastChange = millis();
}

// ==============================================
// MCP23017
// ==============================================
static i2c_master_bus_handle_t mcpBus = nullptr;
static i2c_master_dev_handle_t mcpDev = nullptr;

bool mcpWrite(uint8_t reg, uint8_t value) {
    uint8_t buf[2] = {reg, value};
    return mcpDev && i2c_master_transmit(mcpDev, buf, 2, 100) == ESP_OK;
}

bool mcpRead(uint8_t reg, uint8_t &value) {
    return mcpDev && i2c_master_transmit_receive(mcpDev, &reg, 1, &value, 1, 100) == ESP_OK;
}

bool setupButtons() {
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_1,
        .sda_io_num = (gpio_num_t)MCP_SDA,
        .scl_io_num = (gpio_num_t)MCP_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .intr_priority = 0,
        .trans_queue_depth = 0,
        .flags = { .enable_internal_pullup = 1 },
    };
    if (i2c_new_master_bus(&bus_cfg, &mcpBus) != ESP_OK) {
        ESP_LOGE(TAG, "MCP I2C bus init failed");
        return false;
    }
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = MCP_ADDR,
        .scl_speed_hz = 100000,
        .scl_wait_us = 0,
        .flags = { .disable_ack_check = 0 },
    };
    if (i2c_master_bus_add_device(mcpBus, &dev_cfg, &mcpDev) != ESP_OK) {
        ESP_LOGE(TAG, "MCP device add failed");
        return false;
    }
    // Reset IOCON to BANK=0 (register map may be shifted if a prior firmware
    // left the MCP23017 in banked mode). IOCON is at 0x0A (BANK=0) / 0x05 (BANK=1).
    mcpWrite(0x05, 0x00);
    mcpWrite(0x0A, 0x00);
    if (!mcpWrite(0x00, 0xFF)) return false;
    if (!mcpWrite(0x01, 0xFF)) return false;
    if (!mcpWrite(0x0C, 0xFF)) return false;
    if (!mcpWrite(0x0D, 0xFF)) return false;
    uint8_t test = 0;
    if (!mcpRead(0x12, test)) return false;
    ESP_LOGI(TAG, "MCP23017 ready");
    return true;
}

void buttonTask(void *) {
    uint32_t previous = millis(), lastBRead = previous;
    TickType_t wake = xTaskGetTickCount();
    while (true) {
        const uint32_t started = millis();
        const uint32_t gap = started - previous;
        previous = started;
        if (gap > buttonMaxGap.load()) buttonMaxGap.store(gap);
        uint8_t ports[2] = {};
        bool valid[2];
        valid[0] = mcpRead(0x12, ports[0]);
        valid[1] = mcpRead(0x13, ports[1]);
        const uint32_t now = millis();
        if (valid[1]) lastBRead = now;
        if (!valid[0] || !valid[1]) ++buttonReadErrors;
        for (uint8_t i = 0; i < 5; ++i) {
            const uint8_t pin = BUTTON_PINS[i];
            auto &state = buttonStates[i];
            if (!valid[pin / 8]) { state.invalidate(); continue; }
            const bool pressed = !(ports[pin / 8] & (1u << (pin % 8)));
            if (i == 4 && !state.haveSample) { state.seed(pressed, now); continue; }
            if (!state.update(pressed, now)) continue;
            uint32_t generation = 0;
            if (i == 1) {
                generation = ++buttonBGeneration;
                buttonBHeld.store(state.stable);
                if (!state.stable) stopRecording();
            }
            if (state.stable) {
                const ButtonEvent event = {i, now, generation};
                if (xQueueSend(buttonQueue, &event, 0) != pdTRUE) ++buttonQueueDrops;
            }
        }
        if (now - lastBRead > 500) {
            if (buttonBHeld.exchange(false)) ++buttonBGeneration;
            stopRecording();
        }
        static uint8_t lastB = 0xFF;
        if (ports[1] != lastB) {
            lastB = ports[1];
            ESP_LOGI(TAG, "BtnChg B=0x%02X (center=%d)", ports[1], !(ports[1] & 0x04));
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(10));
    }
}

// ==============================================
// WAV PLAYBACK REQUEST
// ==============================================
void requestCurrentAudio() {
    stopCountdownRinging();
    if (phrases[mode].empty()) {
        printf("DEBUG: Failed to play - Phrases EMPTY\n");
        return;
    }
    if (recordingBusy.load()) {
        printf("DEBUG: Failed to play - SYSTEM BUSY\n");
        return;
    }
    if (!sdReady) {
        audioStatus.store(4);
        printf("DEBUG: Failed to play - SD NOT READY\n");
        return;
    }
    if (!speakerReady || !audioQueue) {
        audioStatus.store(5);
        printf("DEBUG: Failed to play - SPEAKER NOT READY\n");
        return;
    }
    AudioCommand cmd = {};
    cmd.stop = false;
    makePhraseFilename(cmd.filename, sizeof(cmd.filename));
    xQueueOverwrite(audioQueue, &cmd);
    printf("DEBUG: SUCCESS! Pushed to queue: %s\n", cmd.filename);
    ESP_LOGI(TAG, "Requested audio: %s", cmd.filename);
}

void checkButtons() {
    if (!buttonsReady || !buttonQueue) return;
    ButtonEvent event;
    for (int n = 0; n < 32 && xQueueReceive(buttonQueue, &event, 0) == pdTRUE; ++n) {
        const uint32_t age = (uint32_t)millis() - event.at;
        ESP_LOGI(TAG, "Button %s DOWN, dispatch=%lu ms", event.index == 4 ? "CENTER" :
                 event.index == 3 ? "KNOB" : event.index == 0 ? "A" : event.index == 1 ? "B" : "C",
                 (unsigned long)age);
        if (event.index == 4) { centerPressAt.store(event.at); centerPressPending.store(true); continue; }
        if (event.index == 3) { knobPressAt.store(event.at); knobPressPending.store(true); continue; }
        // A/B/C are FlirtBot-only; their audio/I2S resources are released during AI Mode.
        if (isAiModeActive()) continue;
        if (event.index == 1) {
            if (buttonBHeld.load() && buttonBGeneration.load() == event.generation) {
                recordingButtonGeneration = event.generation;
                startRecording();
            }
        } else {
            if (recordingBusy.load())
                ESP_LOGI(TAG, "Button action restricted: upload/recording busy");
            if (event.index == 0) toggleLanguage();
        }
    }
    static uint32_t lastReport = 0, oldErrors = 0, oldDrops = 0;
    const uint32_t now = millis();
    if (now - lastReport >= 5000) {
        lastReport = now;
        const uint32_t errors = buttonReadErrors.load(), drops = buttonQueueDrops.load();
        const uint32_t gap = buttonMaxGap.exchange(0);
        if (errors != oldErrors || drops != oldDrops || gap > 30)
            ESP_LOGW(TAG, "Buttons: max scan gap=%lu ms, I2C errors=%lu, queue drops=%lu",
                     (unsigned long)gap, (unsigned long)errors, (unsigned long)drops);
        oldErrors = errors; oldDrops = drops;
    }
}

// ==============================================
// LIS2DH12
// ==============================================
bool accelWrite(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(ACC_ADDR);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

bool accelRead(uint8_t reg, uint8_t &value) {
    Wire.beginTransmission(ACC_ADDR);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(ACC_ADDR, (uint8_t)1) != 1) return false;
    value = Wire.read();
    return true;
}

bool setupAccelerometer() {
    uint8_t id = 0;
    if (!accelRead(0x0F, id) || id != 0x33) {
        ESP_LOGW(TAG, "LIS2DH12 unavailable");
        return false;
    }
    if (!accelWrite(0x20, 0x57)) return false;
    if (!accelWrite(0x23, 0x88)) return false;
    ESP_LOGI(TAG, "LIS2DH12 ready");
    return true;
}

bool readAcceleration(int16_t &x, int16_t &y, int16_t &z) {
    Wire.beginTransmission(ACC_ADDR);
    Wire.write(0x28 | 0x80);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(ACC_ADDR, (uint8_t)6) != 6) return false;
    uint8_t xl = Wire.read(), xh = Wire.read();
    uint8_t yl = Wire.read(), yh = Wire.read();
    uint8_t zl = Wire.read(), zh = Wire.read();
    x = (int16_t)((xh << 8) | xl) >> 4;
    y = (int16_t)((yh << 8) | yl) >> 4;
    z = (int16_t)((zh << 8) | zl) >> 4;
    return true;
}

void resetShake() {
    shakeState = WAIT_FIRST;
    firstShakeTime = 0;
}

void checkShake() {
    if (recordingBusy.load()) return;
    if (!accelerometerReady) return;
    unsigned long now = millis();
    if (now - lastAccelRead < ACC_SAMPLE_MS) return;
    lastAccelRead = now;
    int16_t x, y, z;
    if (!readAcceleration(x, y, z)) {
        havePreviousSample = false;
        resetShake();
        return;
    }
    if (!havePreviousSample) {
        prevX = x; prevY = y; prevZ = z;
        havePreviousSample = true;
        return;
    }
    int motion = abs((int)x - prevX) + abs((int)y - prevY) + abs((int)z - prevZ);
    prevX = x; prevY = y; prevZ = z;
    bool strong = motion >= SHAKE_THRESHOLD;
    bool released = motion < SHAKE_RELEASE_THRESHOLD;
    if (shakeState != WAIT_FIRST && now - firstShakeTime > DOUBLE_SHAKE_WINDOW) {
        resetShake();
        return;
    }
    switch (shakeState) {
        case WAIT_FIRST:
            if (strong) {
                firstShakeTime = now;
                shakeState = WAIT_RELEASE;
                ESP_LOGI(TAG, "Strong shake 1/2");
            }
            break;
        case WAIT_RELEASE:
            if (released) shakeState = WAIT_SECOND;
            break;
        case WAIT_SECOND:
            if (strong) {
                ESP_LOGI(TAG, "Strong shake 2/2");
                switchMode();
                resetShake();
            }
            break;
    }
}

// ==============================================
// SD CARD / I2S SPEAKER
// ==============================================
bool setupSD() {
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);
    SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
    bool mounted=false;
    for (int attempt=0; attempt<3 && !mounted; ++attempt) {
        delay(150);
        mounted=SD.begin(SD_CS, SPI, attempt==0 ? 4000000 : 1000000);
        if (!mounted) {
            SD.end();
            digitalWrite(SD_CS, HIGH);
            ESP_LOGW(TAG, "SD mount attempt %d failed", attempt+1);
        }
    }
    if (!mounted) {
        ESP_LOGW(TAG, "SD mount failed; library remains read-only");
        return false;
    }
    ESP_LOGI(TAG, "SD card initialized");
    ESP_LOGI(TAG, "SD size: %llu MB", (unsigned long long)(SD.cardSize() / (1024ULL * 1024ULL)));
    return true;
}

constexpr size_t SPEAKER_DMA_FRAMES = 6 * 240;
static const int16_t speakerSilence[SPEAKER_DMA_FRAMES * 2] = {};

bool setupSpeaker() {
    i2s_chan_config_t chanCfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    chanCfg.dma_desc_num = 6;
    chanCfg.dma_frame_num = 240;
    chanCfg.auto_clear_after_cb = true;
    esp_err_t err = i2s_new_channel(&chanCfg, &speakerChannel, nullptr);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2S new channel failed: %d", err);
        return false;
    }
    i2s_std_config_t cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)SPK_BCLK,
            .ws = (gpio_num_t)SPK_WS,
            .dout = (gpio_num_t)SPK_DATA,
            .din = I2S_GPIO_UNUSED,
            .invert_flags = { .mclk_inv = false, .bclk_inv = false, .ws_inv = false }
        }
    };
    err = i2s_channel_init_std_mode(speakerChannel, &cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2S init failed: %d", err);
        i2s_del_channel(speakerChannel);
        speakerChannel = nullptr;
        return false;
    }
    ESP_LOGI(TAG, "I2S speaker initialized");
    return true;
}

// ==============================================
// WAV FILE READER
// ==============================================
uint16_t readU16(File &file) {
    uint8_t b[2];
    if (file.read(b, 2) != 2) return 0;
    return (uint16_t)b[0] | ((uint16_t)b[1] << 8);
}
uint32_t readU32(File &file) {
    uint8_t b[4];
    if (file.read(b, 4) != 4) return 0;
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}

struct WavInfo {
    uint32_t sampleRate = 0;
    uint16_t channels = 0;
    uint16_t bits = 0;
    uint32_t dataPosition = 0;
    uint32_t dataSize = 0;
    bool recordedVoice = false;
};

bool parseWav(File &file, WavInfo &info) {
    char id[4];
    if (file.read((uint8_t *)id, 4) != 4 || memcmp(id, "RIFF", 4) != 0) return false;
    uint32_t riffSize = readU32(file);
    if ((uint64_t)riffSize + 8 != file.size()) return false;
    if (file.read((uint8_t *)id, 4) != 4 || memcmp(id, "WAVE", 4) != 0) return false;
    bool fmtFound = false;
    bool dataFound = false;
    while (file.available() >= 8) {
        if (file.read((uint8_t *)id, 4) != 4) break;
        uint32_t chunkSize = readU32(file);
        uint32_t chunkStart = file.position();
        uint64_t next = (uint64_t)chunkStart + chunkSize + (chunkSize & 1U);
        if (next > file.size()) return false;
        if (memcmp(id, "fmt ", 4) == 0) {
            if (fmtFound || chunkSize < 16) return false;
            uint16_t format = readU16(file);
            info.channels = readU16(file);
            info.sampleRate = readU32(file);
            uint32_t byteRate = readU32(file);
            uint16_t blockAlign = readU16(file);
            info.bits = readU16(file);
            if (format != 1 || blockAlign != info.channels * 2 || (uint64_t)info.sampleRate * blockAlign != byteRate) return false;
            fmtFound = true;
        }
        if (memcmp(id, "FBRC", 4) == 0 && chunkSize == 0) info.recordedVoice = true;
        if (memcmp(id, "data", 4) == 0) {
            if (dataFound) return false;
            info.dataPosition = chunkStart;
            info.dataSize = chunkSize;
            dataFound = true;
        }
        if (!file.seek((uint32_t)next)) return false;
    }
    if (file.position() != file.size() || !fmtFound || !dataFound) return false;
    if (info.channels != 1 && info.channels != 2) return false;
    if (info.bits != 16 || info.sampleRate < 8000 || info.sampleRate > 48000) return false;
    if (!info.dataSize || info.dataSize % (info.channels * 2)) return false;
    return file.seek(info.dataPosition);
}

// ==============================================
// AUDIO TASK
// ==============================================
esp_err_t ensureSpeakerClock(uint32_t rate) {
    static bool running = false;
    static uint32_t activeRate = 0;
    if (running && activeRate == rate) return ESP_OK;
    if (running) {
        esp_err_t err = i2s_channel_disable(speakerChannel);
        if (err != ESP_OK) return err;
        running = false;
    }
    i2s_std_clk_config_t clk = I2S_STD_CLK_DEFAULT_CONFIG(16000);
    clk.sample_rate_hz = rate;
    esp_err_t err = i2s_channel_reconfig_std_clock(speakerChannel, &clk);
    if (err != ESP_OK) return err;
    size_t loaded = 0;
    err = i2s_channel_preload_data(speakerChannel, speakerSilence, sizeof(speakerSilence), &loaded);
    if (err != ESP_OK || loaded != sizeof(speakerSilence)) return err == ESP_OK ? ESP_FAIL : err;
    err = i2s_channel_enable(speakerChannel);
    if (err != ESP_OK) return err;
    running = true;
    activeRate = rate;
    vTaskDelay(pdMS_TO_TICKS(60));
    ESP_LOGI(TAG, "Speaker clock continuous at %lu Hz", (unsigned long)rate);
    return ESP_OK;
}

void playC4() {
    // Visual-only emergency animation. The emergency audio was removed from the
    // open-source release because its copyright/license could not be confirmed.
    // The LED + OLED animation is driven by the main loop via c4Active/startedAt.
    c4StartedAt.store(millis());
    c4Active.store(true);
    vTaskDelay(pdMS_TO_TICKS(Alert::durationMs + 100));
    c4Active.store(false);
    c4ReturnGreeting.store(true);
}

void audioTask(void *param) {
    AudioCommand cmd = {};
    int16_t output[256 * 2];
    uint8_t input[256 * 4];
    if (ensureSpeakerClock(16000) != ESP_OK) audioStatus.store(5);
    while (true) {
        if (xQueueReceive(audioQueue, &cmd, pdMS_TO_TICKS(25)) != pdTRUE) {
            continue;
        }
        if (cmd.c4) { playC4(); continue; }
        if (cmd.stop) {
            audioPlaying.store(false);
            audioStatus.store(0);
            continue;
        }
        if (cmd.countdownGeneration && cmd.countdownGeneration!=countdownGeneration.load()) continue;
        CountdownPlaybackGuard countdownGuard(cmd.countdownGeneration);
        SDGuard sdGuard;
        
        // 【防崩溃核心】保护SD卡SPI总线
        vTaskDelay(pdMS_TO_TICKS(20)); 
        
        if (uxQueueMessagesWaiting(audioQueue)) continue; 
        if (cmd.countdownGeneration && cmd.countdownGeneration!=countdownGeneration.load()) continue;
        File file = SD.open(cmd.filename, FILE_READ);
        if (!file) {
            audioPlaying.store(false);
            audioStatus.store(2);
            ESP_LOGW(TAG, "WAV missing: %s", cmd.filename);
            printf("DEBUG AUDIO TASK: Cannot open file %s\n", cmd.filename);
            continue;
        }
        WavInfo wav;
        if (!parseWav(file, wav)) {
            audioPlaying.store(false);
            audioStatus.store(3);
            ESP_LOGW(TAG, "Unsupported WAV: %s", cmd.filename);
            printf("DEBUG AUDIO TASK: Unsupported WAV format %s\n", cmd.filename);
            file.close();
            continue;
        }
        const bool recordedVoice = wav.recordedVoice || strncmp(cmd.filename, "/recording_", 11) == 0;
        float recordingGain = 1.0f;
        if (recordedVoice) {
            int peak = 0;
            uint32_t scanned = 0;
            while (scanned < wav.dataSize) {
                if (uxQueueMessagesWaiting(audioQueue) || (cmd.countdownGeneration && cmd.countdownGeneration!=countdownGeneration.load())) break;
                size_t wanted = min(sizeof(input), (size_t)(wav.dataSize - scanned));
                int got = file.read(input, wanted);
                if (got != (int)wanted) break;
                for (int i = 0; i + 1 < got; i += 2) {
                    int sample = (int16_t)((uint16_t)input[i] | ((uint16_t)input[i+1] << 8));
                    peak = max(peak, abs(sample));
                }
                scanned += got;
                if ((scanned % 16384) == 0) vTaskDelay(1);
            }
            if (uxQueueMessagesWaiting(audioQueue)) { file.close(); continue; }
            if (cmd.countdownGeneration && cmd.countdownGeneration!=countdownGeneration.load()) { audioStatus.store(0); file.close(); continue; }
            if (scanned != wav.dataSize || !file.seek(wav.dataPosition)) {
                audioStatus.store(3); file.close(); continue;
            }
            if (peak > 0) recordingGain = min(32.0f, 26000.0f / peak);
            ESP_LOGI(TAG, "Recording playback peak=%d gain=%.2fx", peak, recordingGain);
        }
        esp_err_t err = ensureSpeakerClock(wav.sampleRate);
        if (err != ESP_OK) {
            audioStatus.store(5);
            audioPlaying.store(false);
            ESP_LOGE(TAG, "I2S start error: %d", err);
            file.close();
            continue;
        }
        audioPlaying.store(true);
        audioStatus.store(1);
        ESP_LOGI(TAG, "Playing %s (%lu Hz)", cmd.filename, (unsigned long)wav.sampleRate);
        printf("DEBUG AUDIO TASK: Playing %s\n", cmd.filename);
        uint32_t playedFrames = 0;
        uint32_t outputFrame = 0;
        const uint32_t totalFrames = wav.dataSize / (wav.channels * 2);
        const uint32_t edgeFrames = wav.sampleRate * 30 / 1000;
        int16_t lastLeft = 0, lastRight = 0;
        uint32_t remaining = wav.dataSize;
        bool interrupted = false;
        while (remaining > 0) {
            if (countdownGuard.generation && countdownGuard.generation!=countdownGeneration.load()) break;
            if (uxQueueMessagesWaiting(audioQueue)) {
                interrupted = true;
                break;
            }
            size_t frameBytes = wav.channels * 2;
            size_t frames = min((size_t)256, (size_t)(remaining / frameBytes));
            if (frames == 0) break;
            size_t bytes = frames * frameBytes;
            size_t got = file.read(input, bytes);
            if (got != bytes) break;
            remaining -= got;
            for (size_t i = 0; i < frames; ++i) {
                int16_t left = (int16_t)((uint16_t)input[i * frameBytes] | ((uint16_t)input[i * frameBytes + 1] << 8));
                int16_t right = left;
                if (wav.channels == 2) {
                    right = (int16_t)((uint16_t)input[i * frameBytes + 2] | ((uint16_t)input[i * frameBytes + 3] << 8));
                }
                if (recordedVoice) {
                    int fade = min((uint32_t)(wav.sampleRate / 100), playedFrames++);
                    auto boost = [&](int sample) -> int16_t {
                        int value = (int)(sample * recordingGain * fade / (wav.sampleRate / 100));
                        return (int16_t)max(-32768, min(32767, value));
                    };
                    output[i * 2] = boost(left);
                    output[i * 2 + 1] = boost(right);
                } else {
                    output[i * 2] = left / 2;
                    output[i * 2 + 1] = right / 2;
                }
                uint32_t edge = min(edgeFrames, min(outputFrame, totalFrames - 1 - outputFrame));
                output[i * 2] = (int32_t)output[i * 2] * (int32_t)edge / (int32_t)edgeFrames;
                output[i * 2 + 1] = (int32_t)output[i * 2 + 1] * (int32_t)edge / (int32_t)edgeFrames;
                const int volume = speakerVolume.load();
                output[i * 2] = (int32_t)output[i * 2] * volume / 100;
                output[i * 2 + 1] = (int32_t)output[i * 2 + 1] * volume / 100;
                ++outputFrame;
            }
            size_t written = 0;
            err = i2s_channel_write(speakerChannel, output, frames * 4, &written, 200);
            if (err != ESP_OK || written != frames * 4) {
                audioStatus.store(5);
                ESP_LOGE(TAG, "I2S write failed");
                break;
            }
            lastLeft = output[(frames - 1) * 2];
            lastRight = output[(frames - 1) * 2 + 1];
        }
        if (audioStatus.load() != 5) {
            for (uint32_t pos = 0; pos < edgeFrames;) {
                size_t count = min((uint32_t)256, edgeFrames - pos);
                for (size_t i = 0; i < count; ++i, ++pos) {
                    output[i * 2] = (int32_t)lastLeft * (int32_t)(edgeFrames - 1 - pos) / (int32_t)edgeFrames;
                    output[i * 2 + 1] = (int32_t)lastRight * (int32_t)(edgeFrames - 1 - pos) / (int32_t)edgeFrames;
                }
                size_t written = 0;
                if (i2s_channel_write(speakerChannel, output, count * 4, &written, 500) != ESP_OK || written != count * 4) {
                    audioStatus.store(5); break;
                }
            }
            size_t written = 0;
            if (i2s_channel_write(speakerChannel, speakerSilence, sizeof(speakerSilence), &written, 500) != ESP_OK || written != sizeof(speakerSilence))
                audioStatus.store(5);
            vTaskDelay(pdMS_TO_TICKS((SPEAKER_DMA_FRAMES * 1000 + wav.sampleRate - 1) / wav.sampleRate + 2));
        }
        audioPlaying.store(false);
        file.close();
        if (interrupted) {
        } else {
            if (audioStatus.load() != 5) audioStatus.store(0);
            ESP_LOGI(TAG, "Audio finished");
        }
    }
}

bool setupMicrophone() {
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    esp_err_t err = i2s_new_channel(&channel, nullptr, &microphoneChannel);
    if (err != ESP_OK) return false;
    i2s_pdm_rx_config_t config = {};
    config.clk_cfg = I2S_PDM_RX_CLK_DEFAULT_CONFIG(RECORD_RATE);
    config.slot_cfg = I2S_PDM_RX_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);
    config.gpio_cfg.clk = GPIO_NUM_41;
    config.gpio_cfg.din = GPIO_NUM_40;
    err = i2s_channel_init_pdm_rx_mode(microphoneChannel, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "PDM init: %s", esp_err_to_name(err));
        i2s_del_channel(microphoneChannel);
        microphoneChannel = nullptr;
        return false;
    }
    return true;
}

bool writeRecordingHeader(File &file, uint32_t bytes) {
    uint8_t h[RECORD_WAV_HEADER_SIZE] = {};
    auto u16 = [&](int i, uint16_t v) { h[i] = v; h[i+1] = v >> 8; };
    auto u32 = [&](int i, uint32_t v) {
        for (int j = 0; j < 4; ++j) h[i+j] = v >> (8*j);
    };
    memcpy(h, "RIFF", 4); u32(4, bytes + RECORD_WAV_HEADER_SIZE - 8);
    memcpy(h+8, "WAVEfmt ", 8); u32(16, 16);
    u16(20, 1); u16(22, 1); u32(24, RECORD_RATE);
    u32(28, RECORD_RATE * 2); u16(32, 2); u16(34, 16);
    memcpy(h+36, "FBRC", 4); u32(40, 0);
    memcpy(h+44, "data", 4); u32(48, bytes);
    return file.seek(0) && file.write(h, sizeof(h)) == sizeof(h);
}

void recoverPhraseVoice(const char *path) {
    char backup[80] = {};
    snprintf(backup, sizeof(backup), "%s.bak", path);
    if (!SD.exists(backup)) return;
    File f = SD.open(path, FILE_READ);
    WavInfo info;
    bool valid = f && parseWav(f, info);
    f.close();
    if (valid) {
        SD.remove(backup);
    } else {
        SD.remove(path);
        if (!SD.rename(backup, path)) {
        ESP_LOGE(TAG, "Could not recover %s", path);
        }
    }
}

void recoverAllPhraseVoices() {
    char path[64];
    for (const auto &list : phrases) for (const auto &entry : list)
        for (int lang=0; lang<2; ++lang) {
            voicePath(entry.id, lang, path, sizeof(path));
            recoverPhraseVoice(path);
        }
}

bool publishRecording(const char *temp, const char *path) {
    char backup[80] = {};
    snprintf(backup, sizeof(backup), "%s.bak", path);
    recoverPhraseVoice(path);
    if (SD.exists(backup)) return false;
    const bool hadOld = SD.exists(path);
    if (hadOld && !SD.rename(path, backup)) return false;
    if (!SD.rename(temp, path)) {
        if (hadOld && !SD.rename(backup, path)) {
            ESP_LOGE(TAG, "RESTORE FAILED: %s", path);
        }
        return false;
    }
    if (hadOld && !SD.remove(backup)) {
        ESP_LOGW(TAG, "Old voice backup cleanup pending: %s", backup);
    }
    return true;
}

void recordingTask(void *) {
    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        bool ok = false;
        char path[64] = {}, temp[72] = {};
        snprintf(path, sizeof(path), "%s", recordingTarget);
        snprintf(temp, sizeof(temp), "%s.tmp", path);
        if (xSemaphoreTake(sdMutex, pdMS_TO_TICKS(1500)) == pdTRUE) {
            if (audioQueue) xQueueReset(audioQueue);
            recoverPhraseVoice(path);
            SD.remove(temp);
            File file;
            if (recordingHeld.load() && buttonBGeneration.load() == recordingButtonGeneration) file = SD.open(temp, FILE_WRITE);
            bool enabled = false;
            uint32_t bytes = 0, hash = 2166136261U;
            int peak = 0;
            uint64_t energy = 0;
            if (file && writeRecordingHeader(file, 0)) {
                enabled = i2s_channel_enable(microphoneChannel) == ESP_OK;
                ok = enabled;
            }
            if (ok) {
                recordingStatus.store(2);
                ESP_LOGI(TAG, "REC START %s PCM16 mono 16000Hz", path);
                int16_t samples[512];
                size_t warmup = 1024; 
                while (recordingHeld.load() && buttonBGeneration.load() == recordingButtonGeneration && bytes < MAX_RECORD_BYTES) {
                    size_t got = 0;
                    esp_err_t err = i2s_channel_read(microphoneChannel, samples, sizeof(samples), &got, 200);
                    if (err != ESP_OK || !got || got % 2) { ok = false; break; }
                    if (warmup) {
                        size_t skip = min(warmup, got / 2);
                        warmup -= skip; got -= skip * 2;
                        memmove(samples, samples + skip, got);
                        if (!got) continue;
                    }
                    if (file.write((uint8_t *)samples, got) != got) { ok = false; break; }
                    for (size_t i = 0; i < got; ++i) hash = (hash ^ ((uint8_t *)samples)[i]) * 16777619U;
                    for (size_t i = 0; i < got/2; ++i) {
                        int v = samples[i]; peak = max(peak, abs(v));
                        energy += (int64_t)v * v;
                    }
                    bytes += got;
                    recordingBytes.store(bytes);
                }
                recordingStatus.store(3);
            }
            if (enabled) i2s_channel_disable(microphoneChannel);
            ok = ok && bytes >= (RECORD_RATE * 2 / 4) && peak >= 64 && writeRecordingHeader(file, bytes);
            if (file) { file.flush(); file.close(); }
            if (ok) {
                File verify = SD.open(temp, FILE_READ);
                WavInfo wav;
                ok = verify && verify.size() == bytes + RECORD_WAV_HEADER_SIZE && parseWav(verify, wav) &&
                     wav.recordedVoice && wav.sampleRate == RECORD_RATE && wav.channels == 1 && wav.dataSize == bytes;
                uint32_t diskHash = 2166136261U, total = 0;
                uint8_t block[512];
                while (ok && verify.available()) {
                    int n = verify.read(block, sizeof(block));
                    if (n <= 0) { ok = false; break; }
                    for (int i = 0; i < n; ++i) diskHash = (diskHash ^ block[i]) * 16777619U;
                    total += n;
                }
                verify.close();
                ok = ok && total == bytes && diskHash == hash && publishRecording(temp, path);
            }
            if (ok) {
                snprintf(lastRecording, sizeof(lastRecording), "%s", path);
                ESP_LOGI(TAG, "REC SAVED %s bytes=%lu peak=%d rms=%.1f hash=%08lx VERIFIED",
                         path, (unsigned long)bytes, peak, sqrt((double)energy / (bytes/2)), (unsigned long)hash);
                if (speakerReady && audioQueue) {
                    AudioCommand cmd = {};
                    snprintf(cmd.filename, sizeof(cmd.filename), "%s", path);
                    xQueueOverwrite(audioQueue, &cmd);
                }
            } else {
                SD.remove(temp);
                ESP_LOGE(TAG, "REC FAILED bytes=%lu target=%s (previous voice retained)", (unsigned long)bytes, path);
            }
            xSemaphoreGive(sdMutex);
        }
        recordingHeld.store(false);
        recordingStatus.store(ok ? 4 : 5);
        recordingBusy.store(false); 
    }
}

bool startRecording() {
    if (!libraryWritable || phrases[mode].empty()) return false;
    if (recordingBusy.load()) return false;
    if (!sdReady || !microphoneReady || !recordingTaskHandle) {
        recordingStatus.store(5); return false;
    }
    recordingBusy.store(true);
    makePhraseFilename(recordingTarget, sizeof(recordingTarget));
    recordingHeld.store(true);
    recordingBytes.store(0);
    recordingStatus.store(1);
    stopAudio();
    xTaskNotifyGive(recordingTaskHandle);
    return true;
}

// ==============================================
// USB CONTROL PROTOCOL (debug/control only; WAV upload removed)
// ==============================================
uint32_t hashBytes(uint32_t hash, const uint8_t *bytes, size_t count) {
    for (size_t i = 0; i < count; ++i) hash = (hash ^ bytes[i]) * 16777619U;
    return hash;
}
char usbLine[192];
size_t usbLength = 0;
bool usbOverflow = false;
bool usbReady = false;
void processUSBLine(char *line) {
    if (!strcmp(line, "PING")) {
        printf("UPLOAD_OK PONG v1.0.0 stdin=NONBLOCK SD=%d Speaker=%d Mic=%d\n", sdReady, speakerReady, microphoneReady);
    } else if (!strcmp(line, "C4_IR_LEARN")) {
        irLearnArmed.store(true);
        printf("C4_IR READY: press OK on the remote once\n");
    } else if (!strcmp(line, "C4_IR_STATUS")) {
        printf("C4_IR learned_raw=0x%08lX learning=%d\n", (unsigned long)irLearnedRaw.load(), (int)irLearnArmed.load());
    } else if (!strcmp(line, "PLAY")) {
        if (recordingBusy.load()) { printf("UPLOAD_ERR BUSY\n"); }
        else if (!sdReady || !speakerReady) { printf("UPLOAD_ERR AUDIO_UNAVAILABLE\n"); }
        else { requestCurrentAudio(); printf("UPLOAD_OK PLAY\n"); }
    } else if (!strcmp(line, "REC_START")) {
        printf("REC_%s START\n", startRecording() ? "OK" : "ERR");
    } else if (!strcmp(line, "REC_STOP")) {
        stopRecording(); printf("REC_OK STOP\n");
    } else if (!strcmp(line, "REC_STATUS")) {
        bool busy = recordingBusy.load();
        printf("REC_OK STATUS busy=%d state=%d bytes=%lu last=%s\n", busy,
               recordingStatus.load(), (unsigned long)recordingBytes.load(), busy ? "BUSY" : lastRecording);
    } else if (!strcmp(line, "REC_PLAY")) {
        if (recordingBusy.load() || !speakerReady || !audioQueue || !lastRecording[0]) {
            printf("REC_ERR UNAVAILABLE\n");
        } else {
            stopCountdownRinging();
            AudioCommand cmd = {};
            snprintf(cmd.filename, sizeof(cmd.filename), "%s", lastRecording);
            xQueueOverwrite(audioQueue, &cmd); printf("REC_OK PLAY\n");
        }
    } else if (!strcmp(line, "STATUS")) {
        printf("UPLOAD_OK STATUS mode=%d language=%d phrase=%d playing=%d audio=%d uptime=%lu library=%lu greeting=%u flirting=%u writable=%d\n",
               mode, language, messageIndex, audioPlaying.load(), audioStatus.load(), millis(),
               (unsigned long)libraryRevision, (unsigned)phrases[0].size(), (unsigned)phrases[1].size(), libraryWritable);
    } else if (line[0]) {
        printf("UPLOAD_ERR UNKNOWN_COMMAND\n");
    }
    fflush(stdout);
}

void setupUSBUpload() {
    usb_serial_jtag_driver_config_t config = { .tx_buffer_size = 2048, .rx_buffer_size = 2048 };
    if (!usb_serial_jtag_is_driver_installed()) ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&config));
    usb_serial_jtag_vfs_use_driver();
    usb_serial_jtag_vfs_set_rx_line_endings(ESP_LINE_ENDINGS_LF);
    usb_serial_jtag_vfs_set_tx_line_endings(ESP_LINE_ENDINGS_LF);
    setvbuf(stdout, nullptr, _IONBF, 0);
    int flags = fcntl(STDIN_FILENO, F_GETFL);
    if (flags < 0 || fcntl(STDIN_FILENO, F_SETFL, flags | O_NONBLOCK) < 0) {
        ESP_LOGE(TAG, "USB stdin nonblocking setup failed"); return;
    }
    usbReady = true;
    ESP_LOGI(TAG, "USB WAV uploader ready; stdin NONBLOCK");
}
void pollUSBUpload() {
    if (!usbReady) return;
    for (int i = 0; i < 256; ++i) {
        char c;
        if (read(STDIN_FILENO, &c, 1) != 1) break;
        if (c == '\r') continue;
        if (c == '\n') {
            if (usbOverflow) printf("UPLOAD_ERR LINE_TOO_LONG\n");
            else { usbLine[usbLength] = 0; processUSBLine(usbLine); }
            usbLength = 0; usbOverflow = false;
        } else if ((unsigned char)c < 32 || (unsigned char)c > 126) {
            usbOverflow = true;
        } else if (usbLength < sizeof(usbLine) - 1 && !usbOverflow) {
            usbLine[usbLength++] = c;
        } else usbOverflow = true;
    }
}

// ==============================================
// OLED & LED DISPLAY
// ==============================================
void drawEyes(bool closed, bool shy) {
    if (closed) {
        display.drawFastHLine(27, 27, 24, WHITE);
        display.drawFastHLine(77, 27, 24, WHITE);
    } else if (shy) {
        display.drawRoundRect(27, 23, 24, 11, 5, WHITE);
        display.drawRoundRect(77, 23, 24, 11, 5, WHITE);
    } else {
        display.fillRoundRect(27, 20, 24, 15, 7, WHITE);
        display.fillRoundRect(77, 20, 24, 15, 7, WHITE);
    }
}
void drawMouth(bool open, bool shy) {
    if (open) {
        display.fillRoundRect(59, 37, 10, 10, 4, WHITE);
    } else if (shy) {
        display.drawCircle(64, 41, 3, WHITE);
    } else {
        display.drawLine(57, 40, 61, 43, WHITE);
        display.drawLine(61, 43, 67, 43, WHITE);
        display.drawLine(67, 43, 71, 40, WHITE);
    }
}
void drawScrollingPhrase(const char *text) {
    int textWidth = strlen(text) * 6;
    display.setTextSize(1);
    display.setTextWrap(false);
    if (textWidth <= 124) {
        int x = (128 - textWidth) / 2;
        display.setCursor(x, 54);
        display.print(text);
        return;
    }
    const int gap = 24;
    unsigned long cycle = (unsigned long)(textWidth + gap) * 45;
    int offset = (millis() % cycle) / 45;
    int startX = 4 - offset;
    display.setCursor(startX, 54);
    display.print(text);
    display.setCursor(startX + textWidth + gap, 54);
    display.print(text);
}

void drawFace() {
    if (c4Active.load()) { drawC4(display, c4StartedAt.load(), millis()); return; }
    unsigned long now = millis();
    if (volumeModeActive) {
        int v = (int)speakerVolume.load();
        display.clearDisplay();
        display.setTextColor(WHITE);
        display.setTextSize(1);
        display.setCursor(40, 4);
        display.print("VOLUME");
        display.setTextSize(2);
        display.setCursor(44, 18);
        display.print(v);
        display.setTextSize(1);
        display.setCursor(76, 24);
        display.print("%");
        // Progress bar
        int barW = (int)((long)v * 100 / 100);
        display.drawRect(8, 40, 112, 10, WHITE);
        display.fillRect(10, 42, (int)((long)v * 108 / 100), 6, WHITE);
        display.setTextSize(1);
        display.setCursor(20, 54);
        display.print("knob: +/-5%  press:exit");
        display.display();
        return;
    }
    if (isAiModeActive()) {
        int state = aiGetDeviceState();
        const char* label = "AI MODE";
        switch (state) {
            case 2: label = "CONNECTING"; break;   // WifiConfiguring
            case 3: label = "AI READY"; break;     // Idle
            case 4: label = "CONNECTING"; break;   // Connecting
            case 5: label = "LISTENING"; break;    // Listening
            case 6: label = "SPEAKING"; break;     // Speaking
            case 8: label = "THINKING"; break;     // Activating (waiting answer)
            case 10: label = "ERROR"; break;       // FatalError
        }
        display.clearDisplay();
        display.setTextColor(WHITE);
        display.setTextSize(1);
        display.setCursor(3, 2);
        display.print(label);
        display.setCursor(101, 2);
        display.print("AI");
        bool open = isAiSpeaking() && aiGetAudioLevel() > 15;
        drawEyes(false, false);
        drawMouth(open, false);
        if (state == 3) { display.setCursor(16, 54); display.print("Press center to speak"); }
        display.display();
        return;
    }
    if (!blinking && now - lastBlink >= 3500) { blinking = true; blinkStarted = now; }
    if (blinking && now - blinkStarted >= 140) { blinking = false; lastBlink = now; }
    bool shy = mode == FLIRTING;
    bool speaking = audioPlaying.load();
    bool mouthOpen = speaking && ((now / 180) % 2 == 0);
    display.clearDisplay();
    display.setTextColor(WHITE);
    display.setTextSize(1);
    display.setCursor(3, 2);
    display.print(mode == GREETING ? "GREETING" : "FLIRT");
    display.print(language == ENGLISH ? "/EN" : "/ZH");
    drawEyes(blinking, shy);
    drawMouth(mouthOpen, shy);
    display.drawFastHLine(5, 49, 118, WHITE);
    const Phrase &phrase = currentPhrase();
    const char *text = language == ENGLISH ? phrase.en : phrase.pinyin;
    int status = audioStatus.load();
    if (status == 2) text = "WAV FILE MISSING";
    else if (status == 3) text = "INVALID WAV";
    else if (status == 4) text = "NO SD CARD";
    else if (status == 5) text = "AUDIO ERROR";
    if (recordingBusy.load()) {
        int rec = recordingStatus.load();
        text = rec == 2 ? "REC - RELEASE B" : rec == 3 ? "SAVING WAV..." : "STARTING REC...";
    } else if (recordingStatus.load() == 5) text = "RECORDING ERROR";
    drawScrollingPhrase(text);
    display.display();
}

#include "phone_control.h"

static void keepRGBOff() {
    pinMode(4, OUTPUT); pinMode(5, OUTPUT); digitalWrite(4, LOW);
    auto byte = [](uint8_t value) {
        for (int bit=7; bit>=0; --bit) {
            digitalWrite(5, (value >> bit) & 1); digitalWrite(4, HIGH); digitalWrite(4, LOW);
        }
    };
    for (int i=0;i<4;++i) byte(0);
    for (int i=0;i<36;++i) { byte(0xe0); byte(0); byte(0); byte(0); }
    for (int i=0;i<5;++i) byte(0xff);
    digitalWrite(5, LOW); digitalWrite(4, LOW);
}

void setAllLedsRGB(uint8_t r, uint8_t g, uint8_t b) {
    auto sendByte = [](uint8_t value) {
        for (int bit = 7; bit >= 0; --bit) {
            digitalWrite(5, (value >> bit) & 1);
            digitalWrite(4, HIGH);
            digitalWrite(4, LOW);
        }
    };
    for (int i = 0; i < 4; ++i) sendByte(0);
    for (int i = 0; i < 36; ++i) {
        sendByte(0xE1);  // header + brightness(1)
        sendByte(b);
        sendByte(g);
        sendByte(r);
    }
    for (int i = 0; i < 5; ++i) sendByte(0xFF);
    digitalWrite(5, LOW);
    digitalWrite(4, LOW);
}

void updateAiRGB() {
    int state = aiGetDeviceState();
    uint8_t r = 0, g = 0, b = 0;
    switch (state) {
        case 5:  // kDeviceStateListening — blue breathing
            b = 64; break;
        case 6:  // kDeviceStateSpeaking — green
            g = 64; break;
        case 4:  // kDeviceStateConnecting — yellow
            r = 64; g = 64; break;
        case 2:  // kDeviceStateWifiConfiguring — yellow
            r = 64; g = 64; break;
        case 8:  // kDeviceStateActivating — purple (thinking)
            r = 48; b = 48; break;
        case 10: // kDeviceStateFatalError — orange
            r = 64; g = 24; break;
        default: // idle / unknown — off
            break;
    }
    setAllLedsRGB(r, g, b);
}

void writeLedFrame(const uint8_t r[35], const uint8_t g[35], const uint8_t b[35], uint8_t brightness) {
    auto sendByte = [](uint8_t v) {
        for (int bit = 7; bit >= 0; --bit) { digitalWrite(5, (v >> bit) & 1); digitalWrite(4, HIGH); digitalWrite(4, LOW); }
    };
    for (int i = 0; i < 4; ++i) sendByte(0);
    for (int i = 0; i < 35; ++i) {
        sendByte(0xE0 | (brightness & 0x1F));
        sendByte(b[i]);
        sendByte(g[i]);
        sendByte(r[i]);
    }
    sendByte(0xE0); sendByte(0); sendByte(0); sendByte(0);  // status LED off
    for (int i = 0; i < 5; ++i) sendByte(0xFF);
    digitalWrite(5, LOW);
    digitalWrite(4, LOW);
}

void updateC4LEDs() {
    static bool wasActive = false;
    unsigned long now = millis();
    if (!c4Active.load()) {
        if (wasActive) { setAllLedsRGB(0, 0, 0); wasActive = false; }
        return;
    }
    wasActive = true;
    Alert::Frame f = Alert::frameAt(c4StartedAt.load(), now);
    uint8_t r[35] = {}, g[35] = {}, b[35] = {};
    if (f.phase == 0) {
        // 0-0.6s: red-blue rapid alternating (~10 Hz)
        bool red = ((f.elapsed / 50) % 2) == 0;
        for (int i = 0; i < 35; ++i) { r[i] = red ? 160 : 0; b[i] = red ? 0 : 160; }
        writeLedFrame(r, g, b, 5);
    } else if (f.phase == 1) {
        // 0.6-8.4s: Y-shape red-blue chase along the ring
        int head = ((int)(f.elapsed - 600) / 40) % 35;
        for (int i = 0; i < 35; ++i) {
            int dist = (head - i + 35) % 35;
            if (dist == 0) r[i] = 160;
            else if (dist <= 4) b[i] = 120;
        }
        writeLedFrame(r, g, b, 5);
    } else {
        // 8.4-16.5s: stable blue breathing (never fully off)
        float s = sinf((float)f.elapsed / 350.0f * 6.2831853f);
        uint8_t breath = 3 + (uint8_t)(11.0f * (s + 1.0f) / 2.0f);
        for (int i = 0; i < 35; ++i) b[i] = 160;
        writeLedFrame(r, g, b, breath);
    }
}

extern "C" void app_main(void) {
    initArduino();
    keepRGBOff();
    sdMutex = xSemaphoreCreateMutex();
    configASSERT(sdMutex);
    setupUSBUpload();

    pinMode(ENC_A, INPUT);
    pinMode(ENC_B, INPUT);
    previousEncoderState = (digitalRead(ENC_A) << 1) | digitalRead(ENC_B);

    Wire.begin(OLED_SDA, OLED_SCL, 100000);
    if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
        ESP_LOGE(TAG, "OLED initialization failed");
        while (true) delay(1000);
    }
    display.setRotation(2);
    display.setTextWrap(false);

    buttonsReady = setupButtons();
    if (buttonsReady) {
        uint8_t ports[2] = {};
        const bool validA = mcpRead(0x12, ports[0]);
        const bool validB = mcpRead(0x13, ports[1]);
        for (uint8_t i = 0; i < 5; ++i) {
            const uint8_t pin = BUTTON_PINS[i];
            if (i != 1 && (pin < 8 ? validA : validB))
                buttonStates[i].seed(!(ports[pin / 8] & (1u << (pin % 8))), millis());
        }
    }

    accelerometerReady = setupAccelerometer();
    sdReady = setupSD();
    speakerReady = setupSpeaker();

    if (speakerReady) {
        audioQueue = xQueueCreate(1, sizeof(AudioCommand));
        if (audioQueue) {
            xTaskCreatePinnedToCore(audioTask, "FlirtBotAudio", 8192, nullptr, 3, nullptr, 1);
        } else { speakerReady = false; }
    }

    microphoneReady = setupMicrophone();
    if (microphoneReady && xTaskCreatePinnedToCore(recordingTask, "FlirtBotRec", 8192, nullptr, 3, &recordingTaskHandle, 1) != pdPASS) microphoneReady = false;

    mode = GREETING; language = ENGLISH; messageIndex = 0;

    pinMode(C4_IR_RX_PIN, INPUT);
    const bool irNvsReady = irPreferences.begin("flirt-c4-ir", false);
    if (irNvsReady) irLearnedRaw.store(irPreferences.getUInt("ok", 0));
    attachInterrupt(digitalPinToInterrupt(C4_IR_RX_PIN), c4IRIsr, CHANGE);
    if (xTaskCreatePinnedToCore(c4IRTask, "C4Infrared", 8192, nullptr, 3, nullptr, 0) != pdPASS)
        ESP_LOGE(TAG, "C4 onboard IR receiver task startup failed");
    ESP_LOGI("C4_IR", "GPIO36 ready; learned NEC=0x%08lX", (unsigned long)irLearnedRaw.load());
    
    setupPhoneControl();

    if (buttonsReady) {
        buttonQueue = xQueueCreate(32, sizeof(ButtonEvent));
        if (!buttonQueue || xTaskCreatePinnedToCore(buttonTask, "FlirtBotKeys", 3072, nullptr, 2, nullptr, 0) != pdPASS) {
            buttonsReady = false;
            ESP_LOGE(TAG, "Button sampler startup failed");
        }
    }
    lastBlink = millis();

    ESP_LOGI(TAG, "===========================");
    ESP_LOGI(TAG, "FlirtBot v1.0.0 ready");

    unsigned long lastDraw = 0;

    while (true) {
        xSemaphoreTake(controlMutex, portMAX_DELAY);
        
        if (c4ReturnGreeting.exchange(false)) { mode = GREETING; messageIndex = 0; }
        
        if (c4Pulses.exchange(0)) requestC4();
        
        int targetIdx = irPlayIndex.exchange(-1);
        if (targetIdx != -1) {
            // 【防抖核心】1秒防抖冷却，防止连续狂按导致SD卡崩溃
            static unsigned long lastPlayTime = 0;
            if (millis() - lastPlayTime < 1000) {
                printf("DEBUG MAIN: Play command too fast, ignoring to protect SD card.\n");
            } 
            else {
                lastPlayTime = millis();
                int max_count = currentCount();
                printf("DEBUG MAIN: Received IR Play Index = %d | Total Phrases = %d\n", targetIdx, max_count);
                
                if (max_count > 0 && targetIdx < max_count) { 
                    int oldIndex = messageIndex;
                    messageIndex = targetIdx; 
                    requestCurrentAudio();    
                    messageIndex = oldIndex;  
                    ESP_LOGI(TAG, "IR PLAY: Forced to play index %d", targetIdx);
                } else {
                    printf("DEBUG MAIN: Out of range or empty!\n");
                }
            }
        }
        
        if (irStopAudioPulse.exchange(0)) {
            stopAudio(); 
            ESP_LOGI(TAG, "IR STOP: Audio stopped by remote");
        }

        pollUSBUpload();
        const uint32_t newIRKey = irCandidateRaw.exchange(0);
        if (newIRKey) {
            irLearnedRaw.store(newIRKey);
            if (irNvsReady) irPreferences.putUInt("ok", newIRKey);
            ESP_LOGI("C4_IR", "OK button learned and saved: 0x%08lX", (unsigned long)newIRKey);
            printf("C4_IR OK SAVED 0x%08lX\n", (unsigned long)newIRKey);
        }
        
        checkButtons();

        static uint32_t mainLoopDbg = 0;
        if (millis() - mainLoopDbg >= 5000) {
            mainLoopDbg = millis();
            ESP_LOGI(TAG, "MainLoop heartbeat (AI=%d centerPending=%d knobPending=%d)",
                     (int)isAiModeActive(), (int)centerPressPending.load(), (int)knobPressPending.load());
        }

        // Center button: long-press (>=1.5s) toggles AI Mode, short-press acts.
        if (centerPressPending.load()) {
            const bool held = buttonStates[4].stable;
            const uint32_t elapsed = (uint32_t)millis() - centerPressAt.load();
            if (held && elapsed >= 1500) {
                centerPressPending.store(false);
                ESP_LOGI(TAG, "Center LONG-PRESS: %s AI Mode", isAiModeActive() ? "exit" : "enter");
                if (isAiModeActive()) exitAiMode(); else enterAiMode();
            } else if (!held) {
                centerPressPending.store(false);
                ESP_LOGI(TAG, "Center SHORT-PRESS (held=%lu ms)", (unsigned long)elapsed);
                if (isAiModeActive()) aiToggleListening(); else requestC4();
            }
        }

        // Knob button: long-press (>=1.5s) toggles volume mode, short-press exits/plays.
        if (knobPressPending.load()) {
            const bool held = buttonStates[3].stable;
            if (held && (uint32_t)millis() - knobPressAt.load() >= 1500) {
                knobPressPending.store(false);
                volumeModeActive = !volumeModeActive;
                volumeModeLastChange = millis();
            } else if (!held) {
                knobPressPending.store(false);
                if (volumeModeActive) {
                    volumeModeActive = false;
                } else if (!isAiModeActive()) {
                    if (!stopCountdownRinging()) requestCurrentAudio();
                }
            }
        }
        if (volumeModeActive && (uint32_t)millis() - volumeModeLastChange >= 5000) {
            volumeModeActive = false;
        }

        readEncoder();

        if (!isAiModeActive()) {
            checkShake();
            pollCountdown();
            pollAlarms();
            updateC4LEDs();
        } else {
            updateAiRGB();
        }

        if (millis() - lastDraw >= 80) {
            drawFace();
            lastDraw = millis();
        }

        xSemaphoreGive(controlMutex);
        delay(2);
    }
}