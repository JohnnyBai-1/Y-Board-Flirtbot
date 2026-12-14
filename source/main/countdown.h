#pragma once
// Monotonic countdown: independent of phone time/DST, intentionally RAM-only.
// State belongs to controlMutex. The audio task publishes completion
// atomically.
static int countdownPhase =
    0; // 0 idle, 1 counting down, 2 ringing / waiting for audio
static int64_t countdownDue = 0;
static uint32_t countdownPhrase = 0;
static int countdownLanguage = 0;
static const char *countdownEvent = "timerIdle";
static void clearCountdown(const char *event) {
  countdownPhase = 0;
  countdownEvent = event;
  countdownGeneration.fetch_add(1);
  countdownAudioPending.store(false);
  countdownFinishedAt.store(0);
  countdownPlaybackError.store(0);
}
static void cancelCountdownAudio() {
  if (countdownPhase == 2)
    clearCountdown("timerStopped");
}
static bool stopCountdownRinging() {
  if (countdownPhase != 2)
    return false;
  bool ownAudio=countdownAudioPending.load();
  clearCountdown("timerStopped");
  if(ownAudio)stopAudio();
  return true;
}
static const char *countdownAction(cJSON *o, const char *action) {
  if (!strcmp(action, "countdownStop")) {
    bool ringing = countdownPhase == 2 && countdownAudioPending.load();
    clearCountdown("timerStopped");
    if (ringing)
      stopAudio();
    return nullptr;
  }
  if (strcmp(action, "countdownStart"))
    return "invalid";
  if (countdownPhase || recordingBusy.load() ||
      audioPlaying.load() || !audioQueue || uxQueueMessagesWaiting(audioQueue))
    return "busy";
  int seconds, id, lang;
  if (!integer(o, "seconds", 1, 86400, seconds) ||
      !integer(o, "phrase", 1, INT32_MAX, id) ||
      !integer(o, "alarmLanguage", 0, 1, lang))
    return "invalid";
  if (!phraseExists(id))
    return "missing";
  if (!sdReady || !speakerReady)
    return "audio4";
  if (xSemaphoreTake(sdMutex, 0) != pdTRUE)
    return "sd_busy";
  char path[64];
  voicePath(id, lang, path, sizeof(path));
  File f = SD.open(path, FILE_READ);
  WavInfo wav;
  bool valid = f && parseWav(f, wav);
  f.close();
  xSemaphoreGive(sdMutex);
  if (!valid)
    return "audio2";
  clearCountdown("timerCounting");
  countdownPhrase = id;
  countdownLanguage = lang;
  countdownDue = esp_timer_get_time() + int64_t(seconds) * 1000000;
  countdownPhase = 1;
  return nullptr;
}
static void countdownState(cJSON *o) {
  cJSON_AddNumberToObject(o, "countdownPhase", countdownPhase);
  int64_t remaining =
      countdownPhase == 1
          ? std::max(int64_t(0),
                     (countdownDue - esp_timer_get_time() + 999999) / 1000000)
          : 0;
  cJSON_AddNumberToObject(o, "countdownRemaining", remaining);
  cJSON_AddNumberToObject(o, "countdownPhrase", countdownPhrase);
  cJSON_AddNumberToObject(o, "countdownLanguage", countdownLanguage);
  cJSON_AddStringToObject(o, "countdownEvent", countdownEvent);
}
static void pollCountdown() {
  if (!countdownPhase)
    return;
  if (!phraseExists(countdownPhrase)) {
    bool ringing = countdownPhase == 2 && countdownAudioPending.load();
    clearCountdown("missing");
    if (ringing)
      stopAudio();
    return;
  }
  int64_t now = esp_timer_get_time();
  if (countdownPhase == 1) {
    if (now < countdownDue)
      return;
    countdownPhase = 2;
  }
  if (countdownAudioPending.load())
    return;
  if (countdownPlaybackError.load()) {
    clearCountdown("audio5");
    return;
  }
  // The next loop starts one second after the actual playback completion.
  if (countdownFinishedAt.load() && now - countdownFinishedAt.load() < 1000000)
    return;
  if (recordingBusy.load() ||
      audioPlaying.load() || !audioQueue ||
      uxQueueMessagesWaiting(audioQueue)) {
    countdownEvent = "timerWaiting";
    return;
  }
  if (xSemaphoreTake(sdMutex, 0) != pdTRUE) {
    countdownEvent = "timerWaiting";
    return;
  }
  char path[64];
  voicePath(countdownPhrase, countdownLanguage, path, sizeof(path));
  File f = SD.open(path, FILE_READ);
  WavInfo wav;
  bool valid = f && parseWav(f, wav);
  f.close();
  xSemaphoreGive(sdMutex);
  if (!valid) {
    clearCountdown("audio2");
    return;
  }
  AudioCommand cmd = {};
  snprintf(cmd.filename, sizeof(cmd.filename), "%s", path);
  cmd.countdownGeneration = countdownGeneration.load();
  countdownAudioPending.store(true);
  if (xQueueSend(audioQueue, &cmd, 0) != pdTRUE) {
    countdownAudioPending.store(false);
    countdownEvent = "timerWaiting";
    return;
  }
  countdownEvent = "timerRinging";
}
