#pragma once
#include <stdint.h>

// Stable-level debounce: both edges require 35 ms of fresh, matching samples.
// A failed read or a scheduler gap must not count as evidence of a stable input.
struct ButtonState {
    bool raw = false, stable = false, haveSample = false;
    uint32_t changedAt = 0, sampledAt = 0;
    void seed(bool pressed, uint32_t now) {
        raw = stable = pressed;
        changedAt = sampledAt = now;
        haveSample = true;
    }
    void invalidate() { haveSample = false; }
    bool update(bool pressed, uint32_t now) {
        if (!haveSample || now - sampledAt > 30 || raw != pressed) {
            raw = pressed;
            changedAt = now;
        }
        haveSample = true;
        sampledAt = now;
        if (now - changedAt >= 35 && stable != raw) {
            stable = raw;
            return true;
        }
        return false;
    }
};
