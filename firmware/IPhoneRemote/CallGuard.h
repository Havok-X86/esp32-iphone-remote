#pragma once
#include <cstdint>
#include <cstring>
#include <cstddef>
// Declines a call that is still ringing after 5 s. Pure logic, tested on the
// host. Input: Apple Notification Center Service packets (event, flags,
// category, count, 4-byte id). An answered or ended call is removed by the
// iPhone first, so it is never touched. The id is echoed back unchanged.
class CallGuard {
public:
  static constexpr uint32_t kRingMs=5000,kRetryMs=1000;
  static constexpr uint8_t kMaxTries=3;
  enum class Change : uint8_t { None, Ringing, Ended };
private:
  static constexpr uint8_t kRemoved=2,kIncomingCall=1,kCanDecline=0x10;
  struct Call { bool active,declinable;uint8_t id[4],tries;uint32_t since,last; };
  Call calls_[3]={};
public:
  void reset() { memset(calls_,0,sizeof(calls_)); }
  bool ringing() const { return calls_[0].active || calls_[1].active || calls_[2].active; }
  Change event(const uint8_t *data,size_t length,uint32_t now) {
    if (length<8) return Change::None;
    Call *known=nullptr,*empty=nullptr;
    for (Call &c:calls_) {
      if (c.active && !memcmp(c.id,data+4,4)) known=&c;
      else if (!c.active && !empty) empty=&c;
    }
    if (data[0]>=kRemoved || data[2]!=kIncomingCall) {  // removed, or no longer an incoming call
      if (!known) return Change::None;
      known->active=false;return Change::Ended;
    }
    const bool declinable=data[1]&kCanDecline;
    if (known) { known->declinable=declinable;return Change::None; }  // keeps its 5 s
    if (!empty) return Change::None;
    *empty={true,declinable,{},0,now,0};
    memcpy(empty->id,data+4,4);
    return Change::Ringing;
  }
  // Fills the 6-byte "decline" command when a call is due.
  bool due(uint32_t now,uint8_t *command) {
    for (Call &c:calls_) {
      if (!c.active || !c.declinable || c.tries>=kMaxTries || uint32_t(now-c.since)<kRingMs) continue;
      if (c.tries && uint32_t(now-c.last)<kRetryMs) continue;
      ++c.tries;c.last=now;
      command[0]=2;memcpy(command+1,c.id,4);command[5]=1;  // perform action: negative
      return true;
    }
    return false;
  }
};
