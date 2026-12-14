#pragma once
// AI Mode Adapter — minimal interface. Only forward declarations so main.cpp
// does NOT pull the xiaozhi headers (which collide with Arduino names like
// NetworkInterface). The implementation lives in components/xiaozhi_ai/ai_mode.cpp.
bool enterAiMode();
void exitAiMode();
void aiToggleListening();
bool isAiModeActive();
void setAiVolume(int volume);
bool isAiSpeaking();
int aiGetDeviceState();
int aiGetAudioLevel();
