#pragma once
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include <time.h>
// All access is serialized by controlMutex; disk access also requires sdMutex.
struct Alarm {
  uint32_t id, phrase;
  int32_t minute, repeat, language, voice, enabled, lastDay, onceDay;
};
struct AlarmDisk {
  uint32_t magic = 0x46424133, version = 1, nextId = 1, count = 0;
  Alarm items[16] = {};
  uint32_t hash = 0;
};
static AlarmDisk alarms;
static uint32_t alarmRevision = 1;
static bool alarmWritable = false, clockSynced = false, alarmDirty = false;
static int64_t clockEpoch = 0, clockMono = 0, zoneUntil = 0;
struct ZoneChange {
  int64_t at;
  int offset;
};
static ZoneChange zoneChanges[12];
static int zoneCount = 0;
static char zoneName[80] = {};
static const char *alarmEvent = "none";
static int64_t checkedSecond=-1;
static int64_t clockNow() {
  return clockEpoch + (esp_timer_get_time() - clockMono) / 1000000;
}
static bool clockValid() { return clockSynced && clockNow() < zoneUntil; }
static int clockOffset(int64_t now) {
  int offset = zoneChanges[0].offset;
  for (int i = 1; i < zoneCount && now >= zoneChanges[i].at; i++)
    offset = zoneChanges[i].offset;
  return offset;
}
static int localDay(int64_t now) {
  return (now + clockOffset(now) * 60) / 86400;
}
static int localMinute(int64_t now) {
  return ((now + clockOffset(now) * 60) % 86400) / 60;
}
static bool phraseExists(uint32_t id) {
  for (const auto &list : phrases)
    for (const auto &e : list)
      if (e.id == id)
        return true;
  return false;
}
static uint32_t alarmHash(const AlarmDisk &d) {
  uint32_t h = 2166136261U;
  const auto *p = (const uint8_t *)&d;
  for (size_t i = 0; i < offsetof(AlarmDisk, hash); i++)
    h = (h ^ p[i]) * 16777619U;
  return h;
}
static bool readAlarms(const char *path, AlarmDisk &d) {
  File f = SD.open(path, FILE_READ);
  bool ok = f && f.size() == sizeof(d) &&
            f.read((uint8_t *)&d, sizeof(d)) == sizeof(d);
  f.close();
  if (!ok || d.magic != 0x46424133 || d.version != 1 || d.count > 16 ||
      d.nextId < 1 || d.nextId > INT32_MAX || d.hash != alarmHash(d))
    return false;
  for (unsigned i = 0; i < d.count; i++) {
    const auto &a = d.items[i];
    if (!a.id || a.id >= d.nextId || !a.phrase || a.phrase > INT32_MAX ||
        a.minute < 0 || a.minute >= 1440 || a.repeat < 0 || a.repeat > 2 ||
        a.language < 0 || a.language > 1 || a.voice < 0 || a.voice > 1 ||
        (a.enabled != 0 && a.enabled != 1))
      return false;
    for (unsigned j = 0; j < i; j++)
      if (a.id == d.items[j].id)
        return false;
  }
  return true;
}
static bool saveAlarms(AlarmDisk &d) {
  d.hash = alarmHash(d);
  SD.remove("/fb_alarms.tmp");
  File f = SD.open("/fb_alarms.tmp", FILE_WRITE);
  bool ok = f && f.write((uint8_t *)&d, sizeof(d)) == sizeof(d);
  if (f) {
    f.flush();
    f.close();
  }
  AlarmDisk check;
  if (!ok || !readAlarms("/fb_alarms.tmp", check))
    return false;
  if (SD.exists("/fb_alarms.bak") && !SD.remove("/fb_alarms.bak"))
    return false;
  bool existed = SD.exists("/fb_alarms.dat");
  if (existed && !SD.rename("/fb_alarms.dat", "/fb_alarms.bak"))
    return false;
  if (!SD.rename("/fb_alarms.tmp", "/fb_alarms.dat")) {
    if (existed)
      SD.rename("/fb_alarms.bak", "/fb_alarms.dat");
    return false;
  }
  if (!readAlarms("/fb_alarms.dat", check)) {
    SD.remove("/fb_alarms.dat");
    if (existed)
      SD.rename("/fb_alarms.bak", "/fb_alarms.dat");
    return false;
  }
  SD.remove("/fb_alarms.bak");
  return true;
}
static void loadAlarms() {
  clockSynced = false;
  if (!sdReady)
    return;
  SDGuard guard;
  AlarmDisk d;
  if (readAlarms("/fb_alarms.dat", d)) {
    alarms = d;
    alarmWritable = true;
    return;
  }
  if (readAlarms("/fb_alarms.bak", d)) {
    SD.remove("/fb_alarms.dat");
    if (SD.rename("/fb_alarms.bak", "/fb_alarms.dat")) {
      alarms = d;
      alarmWritable = true;
    }
    return;
  }
  if (SD.exists("/fb_alarms.dat") || SD.exists("/fb_alarms.bak"))
    return;
  alarmWritable = saveAlarms(alarms);
}
static void alarmState(cJSON *o) {
  cJSON_AddBoolToObject(o, "alarmWritable", alarmWritable);
  cJSON_AddNumberToObject(o, "alarmRevision", alarmRevision);
  cJSON_AddBoolToObject(o, "timeSynced", clockValid());
  cJSON_AddStringToObject(o, "zone", zoneName);
  cJSON_AddNumberToObject(o, "epoch", clockSynced ? clockNow() : 0);
  cJSON_AddNumberToObject(o, "zoneUntil", zoneUntil);
  cJSON_AddStringToObject(o, "alarmEvent", alarmEvent);
  cJSON_AddNumberToObject(o, "uptime", esp_timer_get_time() / 1000000);
  cJSON_AddNumberToObject(
      o, "ramFree",
      heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  cJSON_AddNumberToObject(
      o, "ramTotal",
      heap_caps_get_total_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  cJSON_AddNumberToObject(o, "psramFree",
                          heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
  cJSON_AddNumberToObject(o, "psramTotal",
                          heap_caps_get_total_size(MALLOC_CAP_SPIRAM));
  cJSON_AddNumberToObject(o, "wifiClients", WiFi.softAPgetStationNum());
  cJSON_AddStringToObject(o, "wifiIP", WiFi.softAPIP().toString().c_str());
  cJSON_AddBoolToObject(o, "uploading", false);
  cJSON *all = cJSON_AddArrayToObject(o, "alarms");
  for (unsigned i = 0; i < alarms.count; i++) {
    const auto &a = alarms.items[i];
    cJSON *p = cJSON_CreateObject();
    cJSON_AddItemToArray(all, p);
#define AF(k) cJSON_AddNumberToObject(p, #k, a.k)
    AF(id);
    AF(phrase);
    AF(minute);
    AF(repeat);
    AF(language);
    AF(enabled);
    AF(onceDay);
    AF(lastDay);
#undef AF
    cJSON_AddBoolToObject(p, "valid", phraseExists(a.phrase));
  }
}
static const char *alarmAction(cJSON *o, const char *action) {
  if (!strcmp(action, "syncTime")) {
    auto *epoch = cJSON_GetObjectItem(o, "epoch"),
         *until = cJSON_GetObjectItem(o, "until"),
         *changes = cJSON_GetObjectItem(o, "changes");
    const char *zone = cJSON_GetStringValue(cJSON_GetObjectItem(o, "zone"));
    if (!cJSON_IsNumber(epoch) || epoch->valuedouble < 1700000000 ||
        epoch->valuedouble > 4102444800.0 || !cJSON_IsNumber(until) ||
        until->valuedouble <= epoch->valuedouble ||
        until->valuedouble > epoch->valuedouble + 402.0 * 86400 || !zone ||
        strlen(zone) >= sizeof(zoneName) || !cJSON_IsArray(changes))
      return "invalid";
    int count = cJSON_GetArraySize(changes);
    if (count < 1 || count > 12)
      return "invalid";
    ZoneChange candidate[12];
    for (int i = 0; i < count; i++) {
      auto *v = cJSON_GetArrayItem(changes, i),
           *at = cJSON_GetObjectItem(v, "at");
      int off;
      if (!cJSON_IsNumber(at) || at->valuedouble < 0 ||
          at->valuedouble > until->valuedouble ||
          !integer(v, "offset", -840, 840, off))
        return "invalid";
      candidate[i] = {(int64_t)at->valuedouble, off};
      if (i && candidate[i].at <= candidate[i - 1].at)
        return "invalid";
    }
    if (candidate[0].at > (int64_t)epoch->valuedouble)
      return "invalid";
    bool suppressMinute = !clockSynced || llabs((int64_t)epoch->valuedouble-clockNow())>5;
    clockEpoch = (int64_t)epoch->valuedouble;
    clockMono = esp_timer_get_time();
    zoneUntil = (int64_t)until->valuedouble;
    memcpy(zoneChanges, candidate, sizeof(ZoneChange) * count);
    zoneCount = count;
    strcpy(zoneName, zone);
    clockSynced = true;
    // Suppress the sync minute: no boot catch-up or backward-clock duplicate.
    for (unsigned i = 0; i < alarms.count; i++) {
      auto &a = alarms.items[i];
      if (suppressMinute && a.minute == localMinute(clockNow()) &&
          a.lastDay < localDay(clockNow())) {
        a.lastDay = localDay(clockNow());
        alarmDirty = true;
      }
    }
    return nullptr;
  }
  if (!alarmWritable || !sdReady)
    return "readonly";
  int rev, id;
  if (!integer(o, "alarmRevision", 1, INT32_MAX, rev) ||
      !integer(o, "alarmId", 0, INT32_MAX, id))
    return "invalid";
  if ((uint32_t)rev != alarmRevision)
    return "conflict";
  AlarmDisk d = alarms;
  unsigned index = 0;
  while (index < d.count && d.items[index].id != (uint32_t)id)
    index++;
  if (!strcmp(action, "alarmDelete")) {
    if (index == d.count)
      return "missing";
    for (unsigned j = index + 1; j < d.count; j++)
      d.items[j - 1] = d.items[j];
    d.items[--d.count] = {};
  } else if (!strcmp(action, "alarmToggle")) {
    if (index == d.count)
      return "missing";
    int enabled;
    if (!integer(o, "enabled", 0, 1, enabled))
      return "invalid";
    auto &a = d.items[index];
    if (enabled) {
      if (!clockValid())
        return "unsynced";
      if (!phraseExists(a.phrase))
        return "missing";
      int day = localDay(clockNow());
      a.onceDay = day + (localMinute(clockNow()) >= a.minute);
      a.lastDay =
          std::max((int)a.lastDay, day - (localMinute(clockNow()) < a.minute));
    }
    a.enabled = enabled;
  } else if (!strcmp(action, "alarmAdd")) {
    if (!clockValid())
      return "unsynced";
    if (d.count >= 16 || d.nextId >= INT32_MAX)
      return "limit";
    int phrase, minute, repeat, lang, enabled;
    if (!integer(o, "phrase", 1, INT32_MAX, phrase) ||
        !integer(o, "minute", 0, 1439, minute) ||
        !integer(o, "repeat", 0, 2, repeat) ||
        !integer(o, "alarmLanguage", 0, 1, lang) ||
        !integer(o, "enabled", 0, 1, enabled))
      return "invalid";
    if (!phraseExists(phrase))
      return "missing";
    int day = localDay(clockNow()), passed = localMinute(clockNow()) >= minute;
    d.items[d.count++] = {
        d.nextId++, (uint32_t)phrase, minute,        repeat,      lang,
        0,          enabled,          day - !passed, day + passed};
  } else
    return "invalid";
  if (xSemaphoreTake(sdMutex, 0) != pdTRUE)
    return "sd_busy";
  bool ok = saveAlarms(d);
  xSemaphoreGive(sdMutex);
  if (!ok)
    return "save_failed";
  alarms = d;
  ++alarmRevision;
  return nullptr;
}
// No catch-up after boot/time jumps. Busy occurrences are consumed, never
// queued.
static void pollAlarms() {

  if (!clockValid() || !alarmWritable)
    return;
  int64_t now = clockNow();
  if (now == checkedSecond)
    return;
  checkedSecond = now;
  if (alarmDirty && !recordingBusy.load() &&
      xSemaphoreTake(sdMutex, 0) == pdTRUE) {
    if (saveAlarms(alarms)) {
      alarmDirty = false;
      ++alarmRevision;
    } else
      alarmEvent = "save_failed";
    xSemaphoreGive(sdMutex);
  }
  int day = localDay(now), minute = localMinute(now), weekday = (day + 4) % 7;
  for (unsigned i = 0; i < alarms.count; i++) {
    auto &a = alarms.items[i];
    if (!a.enabled || day <= a.lastDay)
      continue;
    bool invalid = !phraseExists(a.phrase),
         expired = a.repeat == 0 && day > a.onceDay;
    bool due = minute == a.minute && (a.repeat != 0 || day == a.onceDay) &&
               (a.repeat != 2 || (weekday >= 1 && weekday <= 5));
    if (!invalid && !expired && !due)
      continue;
    bool busy = recordingBusy.load() ||
                audioPlaying.load() || !audioQueue ||
                uxQueueMessagesWaiting(audioQueue);
    // Consume in RAM even when SD is occupied. Boot cannot trigger until
    // resynced.
    a.lastDay = day;
    alarmDirty = true;
    if (a.repeat == 0 || invalid || expired)
      a.enabled = 0;
    if (xSemaphoreTake(sdMutex, 0) != pdTRUE) {
      alarmEvent = "busy";
      continue;
    }
    bool saved = saveAlarms(alarms);
    if (saved)
      alarmDirty = false;
    ++alarmRevision;
    char path[64];
    voicePath(a.phrase, a.language, path, sizeof(path));
    File f;
    WavInfo w;
    bool valid = false;
    if (saved && !busy && !invalid && !expired) {
      f = SD.open(path, FILE_READ);
      valid = f && parseWav(f, w);
      f.close();
    }
    xSemaphoreGive(sdMutex);
    if (!saved) {
      alarmEvent = "save_failed";
      continue;
    }
    if (invalid) {
      alarmEvent = "missing";
      continue;
    }
    if (expired) {
      alarmEvent = "expired";
      continue;
    }
    if (busy) {
      alarmEvent = "busy";
      continue;
    }
    if (!valid) {
      alarmEvent = "audio2";
      continue;
    }
    AudioCommand cmd = {};
    snprintf(cmd.filename, sizeof(cmd.filename), "%s", path);
    if (xQueueSend(audioQueue, &cmd, 0) == pdTRUE) {
      alarmEvent = "played";
      ESP_LOGI(TAG, "Alarm %lu requested ID %lu", (unsigned long)a.id,
               (unsigned long)a.phrase);
    } else
      alarmEvent = "busy";
  }
}
