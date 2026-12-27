#pragma once
#include <cstdint>
#include "PanelLink.h"
#include "VolumeKnob.h"
// Decides who gets the knob: the radio while the module answers, otherwise the
// iPhone. RadioDrive sets the radio to the knob. The iPhone volume is
// set to the knob whenever the knob comes back to it.
class VolumeRoute {
  bool module_=false,moduleLost_=false,phoneWaiting_=false;
  uint32_t phoneSince_=0;
public:
  // At power-on the module may answer a moment later than the iPhone.
  static constexpr uint32_t kModuleGraceMs=8000;
  bool toModule() const { return module_; }
  void update(bool moduleReady) {
    const bool was=module_;module_=moduleReady;
    if (was && !module_) moduleLost_=true;
    if (module_) moduleLost_=false;
  }
  // True once when the iPhone volume should be set to the knob: the iPhone has
  // just become ready and no module took over the knob, or the module was lost.
  bool phoneSync(bool phoneReady,bool newlyReady,bool moduleKnown,uint32_t now) {
    if (!phoneReady) { phoneWaiting_=moduleLost_=false;return false; }
    if (moduleLost_) { moduleLost_=phoneWaiting_=false;return true; }
    if (newlyReady) { phoneWaiting_=true;phoneSince_=now; }
    if (!phoneWaiting_) return false;
    if (module_) { phoneWaiting_=false;return false; }
    if (moduleKnown && uint32_t(now-phoneSince_)<kModuleGraceMs) return false;
    phoneWaiting_=false;return true;
  }
};
// Moves the iPhone volume to the knob in single steps. With a known volume it
// goes straight there; without one it first goes down to 0.
class PhoneVolumeSync {
  bool active_=false;
  int blindDown_=0,at_=0,checks_=0;
  void from(int known) { blindDown_=known<0?VolumeKnob::levels:0;at_=known<0?0:known; }
public:
  bool active() const { return active_; }
  int level() const { return at_; }
  void start(int known) { active_=true;checks_=1;from(known); }
  void cancel() { active_=false; }
  int step(int knob) const { return blindDown_>0 || at_>knob?-1:at_<knob?1:0; }
  void sent(int step) { if (blindDown_>0) --blindDown_;else at_+=step; }
  // At the target: compares once with the volume the iPhone reports.
  bool finish(int known,int knob) {
    if (checks_>0 && known>=0 && known!=knob) { --checks_;from(known);return false; }
    active_=false;return true;
  }
};
