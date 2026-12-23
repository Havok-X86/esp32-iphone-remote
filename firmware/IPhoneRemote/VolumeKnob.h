#pragma once
#include <cstdint>
// Maps an absolute knob position onto relative iPhone volume steps.
// The iPhone has 16 volume steps -> 17 knob levels (0..16). Hysteresis
// around each boundary stops ADC noise from producing repeated keys.
// The first reading only sets the reference: no keys are sent on boot.
class VolumeKnob {
  bool init_=false;
  int level_=0,pending_=0;
public:
  static constexpr int levels=16;
  static constexpr int hysteresis=48;
  static constexpr int adcMax=4095;
  static int boundary(int k) { return (2*k+1)*adcMax/(2*levels); } // between k and k+1
  static int levelOf(int adc) { return (adc*levels+adcMax/2)/adcMax; }
  bool initialized() const { return init_; }
  int level() const { return level_; }
  int pending() const { return pending_; }
  void reset() { init_=false;pending_=0; }
  void dropPending() { pending_=0; }
  void update(uint16_t adcIn) {
    const int adc=adcIn>adcMax?adcMax:adcIn;
    if (!init_) { level_=levelOf(adc);init_=true;return; }
    for (;;) {
      if (level_<levels && adc>=boundary(level_)+hysteresis) { ++level_;if (pending_<levels) ++pending_;continue; }
      if (level_>0 && adc<=boundary(level_-1)-hysteresis) { --level_;if (pending_>-levels) --pending_;continue; }
      break;
    }
  }
  int take() { if (pending_>0) {--pending_;return 1;} if (pending_<0) {++pending_;return -1;} return 0; }
};
