#pragma once
#include <cstdint>
#include "PanelLink.h"
// Turns signed volume steps into one steady press: the resistance stays on KEY2
// for "step" ms per step and until the knob has rested for "rest" ms. Released is
// the default state. Opposite turns cancel out; a change of direction opens KEY2
// for "gap" ms, so the radio sees two separate buttons.
struct PressTimes { uint16_t step=200,rest=300,gap=100; };
class PressQueue {
  RadioKey key_=RadioKey::None;
  bool learning_=false,gap_=false;
  int pending_=0;                    // steps left, with the one in progress
  uint32_t step_=0,moved_=0,opened_=0;
  void release(uint32_t now) { key_=RadioKey::None;learning_=false;gap_=true;opened_=now; }
public:
  static constexpr int kMax=100;
  static constexpr uint32_t kLearnMs=5000;
  int pending() const { return pending_; }
  bool idle() const { return !pending_ && key_==RadioKey::None && !gap_; }
  RadioKey output() const { return key_; }
  void add(int steps,uint32_t now) {
    if (!steps) return;
    if (!pending_) step_=now;
    pending_+=steps;pending_=pending_>kMax?kMax:pending_<-kMax?-kMax:pending_;moved_=now;
  }
  void stop() { pending_=0;key_=RadioKey::None;learning_=gap_=false; }
  void pause(uint32_t now) { release(now); }  // opens KEY2, keeps the steps left
  // The gap is counted from the moment the module confirms the release.
  bool rested(uint32_t now,const PressTimes &t,bool released) {
    if (gap_ && !released) opened_=now;
    if (gap_ && uint32_t(now-opened_)>=t.gap) gap_=false;
    return !gap_;
  }
  bool hold(RadioKey key,uint32_t now) {
    stop();if (key==RadioKey::None) return false;
    key_=key;learning_=true;step_=now;return true;
  }
  void tick(uint32_t now,const PressTimes &t=PressTimes(),bool released=true) {
    rested(now,t,released);
    if (learning_) { if (uint32_t(now-step_)>=kLearnMs) release(now);return; }
    const RadioKey want=pending_>0?RadioKey::VolUp:pending_<0?RadioKey::VolDown:RadioKey::None;
    if (key_==RadioKey::None) {
      if (want!=RadioKey::None && !gap_) { key_=want;step_=now; }
      return;
    }
    if (want!=RadioKey::None && want!=key_) { release(now);return; }
    if (pending_ && uint32_t(now-step_)>=t.step) { pending_+=pending_>0?-1:1;step_=now; }
    if (!pending_ && uint32_t(now-moved_)>=t.rest) release(now);
  }
};
