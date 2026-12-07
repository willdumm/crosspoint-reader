#pragma once

#include <Arduino.h>
#include <HalStorage.h>
#include <time.h>

#include <cstdarg>
#include <cstdio>

#include "WakeSchedule.h"

// A small breadcrumb log for plugin-scheduled timer wakes, kept on the SD card
// so it survives deep sleep (release builds log only errors, and USB serial is
// gone while asleep). One line per sleep (whether a timer wake was armed, or
// why not) and per timer wake (WiFi join and delivery result). Read it over
// File Transfer. No secrets: never pass credentials, tokens or URLs.
namespace wakelog {

inline constexpr const char* PATH = "/timer-wake.log";
inline constexpr size_t MAX_BYTES = 16 * 1024;  // start over past this

inline void note(const char* fmt, ...) {
  char msg[160];
  va_list args;
  va_start(args, fmt);
  vsnprintf(msg, sizeof(msg), fmt, args);
  va_end(args);

  char stamp[32];
  const time_t now = time(nullptr);
  if (now >= wakeschedule::CLOCK_SET_AFTER) {
    struct tm local;
    localtime_r(&now, &local);
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &local);
  } else {
    snprintf(stamp, sizeof(stamp), "clock-unset+%lums", static_cast<unsigned long>(millis()));
  }

  char line[200];
  const int len = snprintf(line, sizeof(line), "%s %s\n", stamp, msg);
  if (len <= 0) return;
  const size_t size = static_cast<size_t>(len) < sizeof(line) ? static_cast<size_t>(len) : sizeof(line) - 1;

  HalFile file = Storage.open(PATH, O_WRONLY | O_CREAT | O_APPEND);
  if (!file || !file.isOpen()) return;
  if (file.fileSize() > MAX_BYTES) {
    file.close();
    Storage.remove(PATH);
    file = Storage.open(PATH, O_WRONLY | O_CREAT | O_APPEND);
    if (!file || !file.isOpen()) return;
  }
  file.write(reinterpret_cast<const uint8_t*>(line), size);
  file.flush();
}

}  // namespace wakelog
