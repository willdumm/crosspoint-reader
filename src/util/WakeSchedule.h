#pragma once

#include <ctime>
#include <cstdint>
#include <cstring>

// Plugin-declared timer wakes, as pure, host-testable policy.
//
// A plugin asks the reader to wake from deep sleep, fire "sleep.wake", and go
// back to sleep, with a "wake" section in its device.json whose values are the
// usual templates (usually {cfg.*}, so the schedule is set in config.json):
//
//   "wake": { "every": "{cfg.refresh_every}", "at": "{cfg.refresh_at}" }
//
//   every  an interval: "4h", "90m", "1h30m", or bare minutes ("240").
//   at     local times of day, comma-separated: "06:00" or "6:00, 18:30".
//          The device clock's timezone applies.
//
// "at" wins when it parses and the clock is set; otherwise "every" is used.
// Empty, "off" or "0" disables a field. The result is clamped to
// [MIN_WAKE_SECONDS, MAX_WAKE_SECONDS] so a typo cannot drain the battery.
namespace wakeschedule {

inline constexpr uint32_t MIN_WAKE_SECONDS = 60;  // 1 min, for quick on-device tests
inline constexpr uint32_t MAX_WAKE_SECONDS = 7 * 24 * 3600;
inline constexpr int MAX_TIMES = 8;
// time() below this means the clock was never set (no RTC, no SNTP yet).
inline constexpr time_t CLOCK_SET_AFTER = 1735689600;  // 2025-01-01

inline const char* skipSpaces(const char* s) {
  while (*s == ' ' || *s == '\t') s++;
  return s;
}

inline bool isOff(const char* s) {
  s = skipSpaces(s);
  return *s == '\0' || strcmp(s, "off") == 0 || strcmp(s, "0") == 0;
}

// "4h", "90m", "1h30m", "240" (minutes) -> seconds; 0 if empty/off/invalid.
inline uint32_t parseInterval(const char* s) {
  if (s == nullptr || isOff(s)) return 0;
  s = skipSpaces(s);
  uint64_t total = 0;
  bool any = false;
  while (*s) {
    if (*s < '0' || *s > '9') return 0;
    uint64_t n = 0;
    while (*s >= '0' && *s <= '9') {
      n = n * 10 + static_cast<uint64_t>(*s - '0');
      if (n > MAX_WAKE_SECONDS) return 0;
      s++;
    }
    s = skipSpaces(s);
    if (*s == 'h' || *s == 'H') {
      total += n * 3600;
      s++;
    } else if (*s == 'm' || *s == 'M') {
      total += n * 60;
      s++;
    } else if (*s == '\0' && !any) {
      total += n * 60;  // bare number = minutes
    } else {
      return 0;
    }
    any = true;
    s = skipSpaces(s);
  }
  if (!any || total == 0) return 0;
  return static_cast<uint32_t>(total > MAX_WAKE_SECONDS ? MAX_WAKE_SECONDS : total);
}

// "06:00, 18:30" -> minutes after midnight; returns the count (0 = none/invalid).
inline int parseTimes(const char* s, int* minutesOut, int maxOut) {
  if (s == nullptr || isOff(s)) return 0;
  int count = 0;
  s = skipSpaces(s);
  while (*s) {
    int h = 0, m = 0, digits = 0;
    while (*s >= '0' && *s <= '9' && digits < 2) h = h * 10 + (*s++ - '0'), digits++;
    if (digits == 0 || *s != ':') return 0;
    s++;
    digits = 0;
    while (*s >= '0' && *s <= '9' && digits < 2) m = m * 10 + (*s++ - '0'), digits++;
    if (digits != 2 || h > 23 || m > 59) return 0;
    if (count < maxOut) minutesOut[count++] = h * 60 + m;
    s = skipSpaces(s);
    if (*s == ',') s = skipSpaces(s + 1);
    else if (*s != '\0') return 0;
  }
  return count;
}

// Seconds from `now` to the next of the given local times of day, at least
// one minute ahead (a wake that lands a few seconds early must not re-arm for
// the same slot). Uses the process TZ via localtime_r/mktime.
inline uint32_t secondsUntilNextTime(time_t now, const int* minutes, int count) {
  struct tm local;
  localtime_r(&now, &local);
  int64_t best = 0;
  for (int i = 0; i < count; i++) {
    for (int dayOffset = 0; dayOffset <= 1; dayOffset++) {
      struct tm t = local;
      t.tm_mday += dayOffset;
      t.tm_hour = minutes[i] / 60;
      t.tm_min = minutes[i] % 60;
      t.tm_sec = 0;
      t.tm_isdst = -1;
      const int64_t delta = static_cast<int64_t>(mktime(&t)) - static_cast<int64_t>(now);
      if (delta >= 60) {
        if (best == 0 || delta < best) best = delta;
        break;
      }
    }
  }
  return static_cast<uint32_t>(best);
}

inline uint32_t clampWake(uint32_t s) {
  if (s == 0) return 0;
  if (s < MIN_WAKE_SECONDS) return MIN_WAKE_SECONDS;
  if (s > MAX_WAKE_SECONDS) return MAX_WAKE_SECONDS;
  return s;
}

// Seconds until the next wake for one plugin's resolved "every"/"at" strings;
// 0 = no wake.
inline uint32_t nextWake(const char* every, const char* at, time_t now) {
  int times[MAX_TIMES];
  const int n = parseTimes(at, times, MAX_TIMES);
  if (n > 0 && now >= CLOCK_SET_AFTER) return clampWake(secondsUntilNextTime(now, times, n));
  return clampWake(parseInterval(every));
}

}  // namespace wakeschedule
