#pragma once
#include <cstdint>
// Tells a click from a long press for switches 1-3. A click is reported on
// release and goes to the iPhone. A long press goes to the radio module; when
// that is not possible it counts as a click, so a slow press is never lost.
class KeyHold {
  struct Key { bool down,used;uint32_t since; };
  Key keys_[3]={};
  uint8_t clicks_=0;
  int held_=0;  // switch, 0 = none
  uint32_t heldSince_=0;
public:
  static constexpr uint32_t kHoldMs=600,kMinMs=500;  // a long press lasts at least kMinMs for the radio
  void reset() { *this=KeyHold(); }
  void change(int sw,bool down,uint32_t now) {
    Key &k=keys_[sw-1];
    if (!down && k.down && !k.used) clicks_|=uint8_t(1u<<(sw-1));
    k={down,false,now};
  }
  // toModule: bit per switch, set when a long press may go to the module.
  void update(uint32_t now,uint8_t toModule) {
    for (int i=0;i<3;++i) {
      Key &k=keys_[i];
      if (!k.down || k.used || uint32_t(now-k.since)<kHoldMs) continue;
      k.used=true;
      if (!(toModule&(1u<<i))) clicks_|=uint8_t(1u<<i);
      else if (!held_) { held_=i+1;heldSince_=now; }  // one at a time
    }
    if (held_ && (!(toModule&(1u<<(held_-1))) || (!(keys_[held_-1].down && keys_[held_-1].used) && uint32_t(now-heldSince_)>=kMinMs))) held_=0;
  }
  int held() const { return held_; }
  int takeClick() { for (int i=0;i<3;++i) if (clicks_&(1u<<i)) { clicks_&=uint8_t(~(1u<<i));return i+1; } return 0; }
};
