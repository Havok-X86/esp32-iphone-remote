#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
// Levels are perceived brightness 0..255; lampDuty() converts them for PWM.
inline constexpr uint32_t kLampDutyMax=1023;
inline uint32_t lampDuty(uint8_t level) { return (uint32_t(level)*level*kLampDutyMax+32512)/65025; }

// Key press: one soft dip to about a third of the brightness and back.
struct PressFade {
  static constexpr uint32_t durationMs=700;
  static constexpr float depth=0.65f;
  static uint8_t level(uint32_t elapsed) {
    if (elapsed>=durationMs) return 255;
    const float dip=(1.0f-std::cos(6.2831853f*float(elapsed)/durationMs))/2;
    return uint8_t(std::lround(255*(1-depth*dip)));
  }
  // A repeated press continues from the current brightness without a jump.
  static uint32_t restart(uint32_t elapsed) {
    if (elapsed>=durationMs) return 0;
    return elapsed>durationMs/2?durationMs-elapsed:elapsed;
  }
};
// While the volume knob moves, the three lamps form one bar: each is a third of
// 100 %, so 2/3 lights two lamps. Brightness glides, then returns to steady light.
class VolumeGauge {
  bool active_=false;
  int level_=0;
  uint32_t since_=0,last_=0;
  float shown_[3]={255,255,255};
public:
  static constexpr uint32_t holdMs=1500,glideMs=90;
  static uint8_t target(size_t index,int level,int levels) {
    const int part=(level*3-int(index)*levels)*255/levels;
    return uint8_t(part<0?0:part>255?255:part);
  }
  bool active() const { return active_; }
  void cancel() { active_=false; }
  void show(int level,uint32_t now) {
    if (!active_) { last_=now;for (float &v:shown_) v=255; }
    active_=true;level_=level;since_=now;
  }
  void update(uint32_t now,int levels) {
    if (!active_) return;
    const bool hold=uint32_t(now-since_)<holdMs;
    const float share=1.0f-std::exp(-float(uint32_t(now-last_))/glideMs);
    last_=now;
    bool settled=true;
    for (size_t i=0;i<3;++i) {
      const float goal=hold?target(i,level_,levels):255;
      shown_[i]+=(goal-shown_[i])*share;
      if (std::fabs(goal-shown_[i])<1) shown_[i]=goal; else settled=false;
    }
    if (!hold && settled) active_=false;
  }
  uint8_t level(size_t index) const { return uint8_t(std::lround(shown_[index])); }
};
// No device connected: light glides 1 -> 2 -> 3 -> 1.
// On connection: all three blink three times, then return to steady light.
class LampEffects {
  enum class Mode { Idle, Blink, Steady };
  Mode mode_=Mode::Idle;
  uint32_t since_=0;
public:
  static constexpr uint32_t idleStepMs=600,blinkHalfMs=200,blinkMs=6*blinkHalfMs;
  bool active() const { return mode_!=Mode::Steady; }
  const char *name() const { return mode_==Mode::Idle?"idle":mode_==Mode::Blink?"connected_blink":"steady"; }
  // Returns true when the mode changed.
  bool update(bool connected,uint32_t now) {
    const Mode before=mode_;
    if (!connected) mode_=Mode::Idle;
    else if (mode_==Mode::Idle) mode_=Mode::Blink;
    else if (mode_==Mode::Blink && uint32_t(now-since_)>=blinkMs) mode_=Mode::Steady;
    if (mode_==before) return false;
    since_=now;return true;
  }
  // Valid only while active().
  uint8_t level(size_t index,uint32_t now) const {
    const uint32_t elapsed=now-since_;
    if (mode_==Mode::Blink) return (elapsed/blinkHalfMs)%2?255:0;
    const int32_t cycle=3*idleStepMs;
    int32_t distance=int32_t(elapsed%cycle)-int32_t(index*idleStepMs);
    if (distance<0) distance=-distance;
    if (distance>cycle/2) distance=cycle-distance;
    if (distance>=int32_t(idleStepMs)) return 0;
    return uint8_t(std::lround(255*(1+std::cos(3.1415927f*float(distance)/idleStepMs))/2));
  }
};
