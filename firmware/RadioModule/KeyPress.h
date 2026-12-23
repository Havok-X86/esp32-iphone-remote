#pragma once
#include <cstdint>
#include "PanelLink.h"
// Press -> hold -> release -> gap. Released is the default state.
class KeyPress {
  enum class State { Idle, Held, Gap };
  State state_=State::Idle;
  RadioKey key_=RadioKey::None;
  uint32_t since_=0,hold_=0;
public:
  static constexpr uint32_t pressMs=100,gapMs=100,learnMs=3000;
  bool busy() const { return state_!=State::Idle; }
  RadioKey output() const { return state_==State::Held?key_:RadioKey::None; }
  bool start(RadioKey key,uint32_t now,uint32_t holdMs=pressMs) {
    if (busy() || key==RadioKey::None) return false;
    key_=key;since_=now;hold_=holdMs;state_=State::Held;return true;
  }
  void tick(uint32_t now) {
    if (state_==State::Held && uint32_t(now-since_)>=hold_) { state_=State::Gap;since_=now; }
    else if (state_==State::Gap && uint32_t(now-since_)>=gapMs) state_=State::Idle;
  }
};
