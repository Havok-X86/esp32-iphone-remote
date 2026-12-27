#pragma once
#include <cstdint>
// Key 1 (previous, SW3) pressed within 10 s of start and held without a break for 5 s.
// Fires at most once per boot, so a long press later never erases pairings.
class PhoneReset {
  bool held_=false,done_=false;
  uint32_t since_=0;
public:
  static constexpr uint32_t windowMs=10000,holdMs=5000;
  bool done() const { return done_; }
  bool update(bool down,uint32_t uptime) {
    if (done_) return false;
    if (!down) { held_=false;if (uptime>=windowMs) done_=true;return false; }
    if (!held_) {
      if (uptime>=windowMs) { done_=true;return false; }
      held_=true;since_=uptime;
    }
    if (uptime-since_<holdMs) return false;
    done_=true;return true;
  }
};
