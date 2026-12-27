#pragma once
#include <cstdint>
#include "PanelLink.h"
#include "PressQueue.h"
// Everything the radio module shows on KEY2 is decided here, so changing it needs
// no work on the module behind the radio. Settings are kept in the keypad.
struct DriveSettings {
  uint32_t up=4870,down=15000;             // ohms: louder, quieter
  PressTimes times;
  uint16_t wait=3000;                      // ms from the connection to setting the radio volume
  // Ohms, 0 = off: a long press of keys 1, 2, 3 and a call on the iPhone. The six
  // defaults grow by about the same factor, to be easy for the radio to tell apart.
  uint32_t keys[3]={7200,10300,21500},call=33000;
  static constexpr uint32_t kMinOhms=4870,kMaxOhms=100000;  // the module refuses anything else
  static bool ohmsValid(uint32_t ohms) { return ohms>=kMinOhms && ohms<=kMaxOhms; }
  bool valid() const {
    const uint32_t all[]={up,down,keys[0],keys[1],keys[2],call};
    for (int i=0;i<6;++i) {
      if (i>1 && !all[i]) continue;
      if (!ohmsValid(all[i])) return false;
      for (int j=0;j<i;++j) if (all[i]==all[j]) return false;
    }
    return wait<=60000
      && times.step>=50 && times.step<=2000 && times.rest<=2000 && times.gap>=50 && times.gap<=1000;
  }
};
// The radio volume follows the knob. The radio never reports its volume, so when
// it is unknown the keypad first turns it down to 0, then up to the knob.
class RadioDrive {
  enum class Sync : uint8_t { None, Wait, Down };
  PressQueue queue_;
  uint32_t testOhms_=0,testSince_=0,testMs_=0,ringSince_=0,syncSince_=0,special_=0;
  Sync sync_=Sync::None;
  int level_=-1;                           // knob level the radio already has, -1 = take over the next one
  bool ringing_=false,known_=false;
  void cancel() { queue_.stop();testOhms_=0;sync_=Sync::None;level_=-1; }
public:
  static constexpr uint32_t kTestMs=600000,kRingMaxMs=60000;  // the end of a call may never be reported
  DriveSettings settings;
  int pending() const { return queue_.pending(); }
  bool syncing() const { return sync_!=Sync::None; }
  // sameModule: it has not restarted since the last connection, so the radio
  // still has the volume it had then and only the difference is sent.
  void linked(bool sameModule,uint32_t now) { if (!sameModule || !known_) sync(now); }
  void unlinked() { known_=level_>=0 && !syncing() && queue_.idle();queue_.stop();testOhms_=0; }
  void sync(uint32_t now) { cancel();sync_=Sync::Wait;syncSince_=now; }
  // Every loop while connected. knob: -1 = no reading yet.
  void follow(int knob,int radioSteps,uint32_t now) {
    if (knob<0) return;
    if (testOhms_) { level_=knob;return; }
    if (sync_==Sync::Wait) {
      if (uint32_t(now-syncSince_)<settings.wait) return;
      queue_.add(-(radioSteps+radioSteps/5),now);sync_=Sync::Down;return;  // a little more, to be sure of 0
    }
    if (sync_==Sync::Down) {
      if (!queue_.idle()) return;
      sync_=Sync::None;level_=0;
    }
    if (level_>=0) queue_.add(radioPresses(level_,knob,radioSteps),now);
    level_=knob;
  }
  void learn(RadioKey key,uint32_t now) { cancel();queue_.hold(key,now); }
  void test(uint32_t ohms,uint32_t now,uint32_t ms=kTestMs) { cancel();testOhms_=ohms;testSince_=now;testMs_=ms; }
  void stop() { cancel(); }
  // released: the module has confirmed that KEY2 is open. ringing: a call waits
  // on the iPhone. key: 1-3 while that key is held long, else 0. A call goes
  // before a key, and both before the volume, whose steps follow afterwards.
  LinkOutput tick(uint32_t now,bool released,bool ringing=false,int key=0) {
    if (ringing!=ringing_) { ringing_=ringing;ringSince_=now; }
    uint32_t special=key>=1 && key<=3?settings.keys[key-1]:0;
    if (ringing_ && settings.call && uint32_t(now-ringSince_)<kRingMaxMs) special=settings.call;
    if (special!=special_) { special_=special;queue_.pause(now); }
    if (testOhms_ && uint32_t(now-testSince_)>=testMs_) testOhms_=0;
    if (testOhms_) return {testOhms_,RadioKey::None};
    if (special_) return {queue_.rested(now,settings.times,released)?special_:0,RadioKey::None};
    queue_.tick(now,settings.times,released);
    const RadioKey volume=queue_.output();
    return {volume==RadioKey::VolUp?settings.up:volume==RadioKey::VolDown?settings.down:0,volume};
  }
};
