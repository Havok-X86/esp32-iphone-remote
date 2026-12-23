#include <cassert>
#include <cstdio>
#include "../firmware/IPhoneRemote/PhoneReset.h"
static int run(uint32_t down,uint32_t up,uint32_t end=40000) {  // returns fire time or -1
  PhoneReset r;int fired=-1;
  for (uint32_t t=400;t<end;t+=5) if (r.update(t>=down&&t<up,t)) { assert(fired<0);fired=int(t); }
  return fired;
}
int main() {
  assert(run(0,30000)==5400);       // held since power-on
  assert(run(3000,30000)==8000);    // pressed shortly after start
  assert(run(9000,30000)==14000);   // may finish after the window
  assert(run(0,5300)==-1);          // released too early
  assert(run(10000,30000)==-1);     // later long press is harmless
  assert(run(50000,60000)==-1);
  PhoneReset r;                     // interrupted press starts over
  assert(!r.update(true,1000)&&!r.update(false,4000)&&!r.update(true,4010)&&!r.update(true,8000)&&r.update(true,9010));
  std::puts("PASS: phone reset only for an unbroken 5 s hold begun within 10 s of start");
}
