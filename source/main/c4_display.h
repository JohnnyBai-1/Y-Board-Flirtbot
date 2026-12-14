#pragma once
#include <Adafruit_SSD1306.h>
#include <algorithm>
#include "alert_timeline.h"

void render(Adafruit_SSD1306 &display, const Alert::Frame &frame) {
  display.clearDisplay();
  if (!frame.active) return;
  display.setTextColor(SSD1306_WHITE);

  // Animated "EMERGENCY CALL" title.
  display.setTextSize(2);
  display.setCursor(4, 6);
  display.print("EMERGENCY");
  display.setCursor(28, 26);
  display.print("CALL");

  // Animated phone/siren indicator: a rotating 3-arm symbol (non-blocking).
  const int cx = 108, cy = 52;
  const float rot = (frame.elapsed % 1200) * (6.2831853f / 1200);
  for (int arm = 0; arm < 3; ++arm) {
    const float a = rot + arm * (6.2831853f / 3);
    display.drawLine(cx, cy, cx + (int)(9 * cosf(a)), cy + (int)(9 * sinf(a)), SSD1306_WHITE);
  }
  display.drawCircle(cx, cy, 2, SSD1306_WHITE);

  // Blinking status line.
  display.setTextSize(1);
  if ((frame.elapsed / 400) % 2 == 0) {
    display.setCursor(6, 52);
    display.print(frame.phase == 0 ? "CALLING..." : frame.phase == 1 ? "EMERGENCY" : "CALLING...");
  }

  // Pulsing border (non-blocking, time-based).
  if ((frame.elapsed / 300) % 2 == 0) display.drawRect(0, 0, 128, 64, SSD1306_WHITE);
}

inline void drawC4(Adafruit_SSD1306 &display, uint32_t start, uint32_t now) {
    const uint32_t elapsed = std::min(uint32_t(now-start), Alert::durationMs);
    render(display, Alert::frameAt(0, elapsed));
    display.display();
}
