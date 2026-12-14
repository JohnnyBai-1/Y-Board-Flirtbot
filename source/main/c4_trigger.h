#pragma once
#include <stdint.h>
// A stable LOW arms one rising edge. Boot HIGH and held HIGH never retrigger.
struct C4Trigger {
    bool raw=false, stable=false, seeded=false, armed=false;
    uint32_t changed=0;
    bool update(bool high, uint32_t now) {
        if (!seeded) { seeded=true; raw=stable=high; changed=now; return false; }
        if (high!=raw) { raw=high; changed=now; }
        if (uint32_t(now-changed)<5) return false;
        if (!raw) armed=true;
        if (raw==stable) return false;
        stable=raw;
        if (stable && armed) { armed=false; return true; }
        return false;
    }
};
