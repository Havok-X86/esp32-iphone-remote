#include "../firmware/IPhoneRemote/VolumeKnob.h"
#include <cassert>
#include <cstdio>
int main(){
  VolumeKnob k; k.update(2048); assert(k.initialized()&&k.level()==8&&k.pending()==0);
  // noise around the reference produces nothing
  for(int i=0;i<200;++i) k.update(uint16_t(2048+(i%2?60:-60)));
  assert(k.pending()==0);
  // noise right at a boundary produces at most one step, never oscillation
  VolumeKnob b; b.update(uint16_t(VolumeKnob::boundary(8)-10));
  for(int i=0;i<200;++i) b.update(uint16_t(VolumeKnob::boundary(8)+(i%2?40:-40)));
  assert(b.pending()==0);
  // full sweep up = 8 steps up, sweep down = 16 steps down
  k.update(4095); assert(k.level()==16&&k.pending()==8);
  int ups=0; while(int s=k.take()){assert(s==1);++ups;} assert(ups==8);
  k.update(0); assert(k.level()==0&&k.pending()==-16);
  k.dropPending(); assert(k.take()==0);
  // opposite moves cancel before sending
  k.update(4095); k.update(0); assert(k.pending()==0);
  // reset: next reading only re-references
  k.reset(); k.update(4095); assert(k.pending()==0&&k.level()==16);
  std::puts("PASS: volume knob steps, hysteresis, no boot jump"); return 0;
}
