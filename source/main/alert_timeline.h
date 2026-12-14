#pragma once
#include <stdint.h>

namespace Alert {
constexpr uint32_t durationMs = 16550;  // emergency.pcm 16.55s
struct Frame {
  uint32_t elapsed;
  bool active;
  // phase: 0 = red-blue rapid alternating (0-0.6s), 1 = Y-shape chase (0.6-8.4s),
  //        2 = blue breathing (8.4-16.5s)
  uint8_t phase;
};
inline Frame frameAt(uint32_t start, uint32_t now) {
  const uint32_t elapsed = now - start;  // millis rollover safe
  const bool active = elapsed < durationMs;
  uint8_t phase = 0;
  if (elapsed >= 8400) phase = 2;
  else if (elapsed >= 600) phase = 1;
  return {elapsed, active, phase};
}
}
