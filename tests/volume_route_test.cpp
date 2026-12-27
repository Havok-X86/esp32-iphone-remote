#include <cassert>
#include <cstdio>
#include "../firmware/IPhoneRemote/VolumeRoute.h"
int main() {
  VolumeRoute r;
  r.update(false);assert(!r.toModule());
  r.update(true);assert(r.toModule());
  r.update(false);assert(!r.toModule());                 // lost: the iPhone gets it

  VolumeRoute p;                                         // no module paired: at once
  assert(p.phoneSync(true,true,false,100) && !p.phoneSync(true,false,false,200));
  assert(!p.phoneSync(true,true,true,1000) && !p.phoneSync(true,false,true,8999) && p.phoneSync(true,false,true,9000));
  assert(!p.phoneSync(true,false,true,20000));
  assert(!p.phoneSync(true,true,true,30000));p.update(true);
  assert(!p.phoneSync(true,false,true,31000));p.update(false);
  assert(p.phoneSync(true,false,true,60000) && !p.phoneSync(true,false,true,60001));  // module lost: once, at once
  p.update(true);p.update(false);p.update(true);
  assert(!p.phoneSync(true,false,true,61000));           // already back
  p.update(false);assert(!p.phoneSync(false,false,true,62000) && !p.phoneSync(true,false,true,62500));
  assert(!p.phoneSync(true,true,true,70000) && !p.phoneSync(false,false,true,71000) && !p.phoneSync(true,false,true,90000));

  PhoneVolumeSync s;auto run=[&](int phone,int known,int knob) {
    int n=0;s.start(known);
    while (int d=s.step(knob)) { phone=phone+d<0?0:phone+d>16?16:phone+d;s.sent(d);assert(++n<=32); }
    if (!s.finish(phone,knob)) { while (int d=s.step(knob)) { phone+=d;s.sent(d);++n; } assert(s.finish(phone,knob)); }
    assert(phone==knob && !s.active());return n;
  };
  assert(run(12,12,5)==7 && run(3,3,10)==7 && run(8,8,8)==0);  // known volume: no dip to silence
  assert(run(9,-1,6)==22 && run(0,-1,16)==32);
  assert(run(4,6,8)==4);                                       // a wrong reading is corrected once
  s.start(4);assert(s.step(6)==1);s.sent(1);assert(s.step(2)==-1);  // knob turned during sync
  assert(!s.finish(9,2) && s.finish(9,2));                     // an iPhone that ignores steps does not loop
  std::puts("PASS: knob goes to the radio or the iPhone, iPhone volume follows on return");
}
