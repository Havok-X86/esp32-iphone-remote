#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
enum class PanelEventKind { Switch, Pot };
struct PanelEvent { PanelEventKind kind; uint8_t channel; uint16_t value; };
struct PanelEvents { std::array<PanelEvent,4> events{}; size_t count=0; };
class PanelModel {
  bool initialized_=false;
  std::array<bool,3> stable_{};
  std::array<bool,3> candidate_{};
  std::array<uint32_t,3> since_{};
  std::array<uint16_t,8> samples_{};
  size_t sampleIndex_=0;
  uint32_t sampleSum_=0;
  uint16_t raw_=0,filtered_=0,lastReported_=0;
public:
  static constexpr uint32_t debounceMs=30;
  static constexpr uint16_t adcMax=4095;
  static constexpr uint16_t potDeadband=32;
  bool initialized() const { return initialized_; }
  uint16_t potRaw() const { return raw_; }
  uint16_t potFiltered() const { return filtered_; }
  uint8_t potPercent() const { return uint8_t((uint32_t(filtered_)*100+adcMax/2)/adcMax); }
  uint8_t switchMask() const {
    uint8_t result=0;
    for (size_t i=0;i<3;++i) if (stable_[i]) result|=uint8_t(1u<<i);
    return result;
  }
  PanelEvents update(uint8_t mask,uint16_t adc,uint32_t now) {
    PanelEvents out;
    raw_=adc>adcMax?adcMax:adc;
    if (!initialized_) {
      for (size_t i=0;i<3;++i) {stable_[i]=candidate_[i]=(mask&(1u<<i))!=0;since_[i]=now;}
      samples_.fill(raw_);sampleSum_=uint32_t(raw_)*samples_.size();
      filtered_=lastReported_=raw_;initialized_=true;return out;
    }
    for (size_t i=0;i<3;++i) {
      const bool raw=(mask&(1u<<i))!=0;
      if (raw!=candidate_[i]) {candidate_[i]=raw;since_[i]=now;}
      if (stable_[i]!=candidate_[i] && uint32_t(now-since_[i])>=debounceMs) {
        stable_[i]=candidate_[i];
        out.events[out.count++]={PanelEventKind::Switch,uint8_t(i),uint16_t(stable_[i])};
      }
    }
    sampleSum_-=samples_[sampleIndex_];samples_[sampleIndex_]=raw_;sampleSum_+=raw_;
    sampleIndex_=(sampleIndex_+1)%samples_.size();
    filtered_=uint16_t(sampleSum_/samples_.size());
    const uint16_t delta=filtered_>lastReported_?filtered_-lastReported_:lastReported_-filtered_;
    if (delta>=potDeadband) {
      lastReported_=filtered_;
      out.events[out.count++]={PanelEventKind::Pot,0,filtered_};
    }
    return out;
  }
};
