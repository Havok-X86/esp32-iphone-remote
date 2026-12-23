#include <cassert>
#include <cstdio>
#include "../firmware/IPhoneRemote/CallGuard.h"
using C=CallGuard::Change;
static C send(CallGuard &g,uint8_t event,uint8_t flags,uint8_t category,uint8_t id,uint32_t now) {
  const uint8_t p[8]={event,flags,category,1,id,0x22,0x33,0x44};return g.event(p,8,now);
}
int main() {
  uint8_t c[6];
  { CallGuard g;  // still ringing after 5 s: declined
    assert(send(g,0,0x18,1,7,1000)==C::Ringing);
    assert(!g.due(5999,c) && g.due(6000,c));
    assert(c[0]==2 && c[1]==7 && c[2]==0x22 && c[3]==0x33 && c[4]==0x44 && c[5]==1);
    assert(!g.due(6500,c) && g.due(7000,c) && g.due(8000,c) && !g.due(20000,c));  // three tries at most
    assert(send(g,2,0,1,7,20001)==C::Ended && !g.due(30000,c)); }
  { CallGuard g;  // answered or given up within 5 s: untouched
    send(g,0,0x18,1,7,0);assert(send(g,2,0,1,7,4900)==C::Ended && !g.due(60000,c)); }
  { CallGuard g;  // changed into something else (e.g. an active call): untouched
    send(g,0,0x18,1,7,0);assert(send(g,1,0x10,12,7,3000)==C::Ended && !g.due(60000,c)); }
  { CallGuard g;  // an update does not restart the 5 s
    send(g,0,0x18,1,7,0);assert(send(g,1,0x18,1,7,4000)==C::None && g.due(5000,c)); }
  { CallGuard g;  // messages, missed calls, voicemail, short packets
    for (int k=0;k<256;++k) if (k!=1) assert(send(g,0,0x18,uint8_t(k),uint8_t(k),0)==C::None);
    const uint8_t cut[4]={0,0x18,1,1};assert(g.event(cut,4,0)==C::None && !g.due(60000,c)); }
  { CallGuard g;  // the phone offers no decline action
    send(g,0,0x08,1,7,0);assert(!g.due(60000,c)); }
  { CallGuard g;  // second call has its own 5 s; ending the first leaves it alone
    send(g,0,0x18,1,1,0);send(g,0,0x18,1,2,3000);send(g,2,0,1,1,4000);
    assert(!g.due(7999,c) && g.due(8000,c) && c[1]==2);
    g.reset();assert(!g.due(60000,c)); }
  { CallGuard g;  // clock wrap
    send(g,0,0x18,1,7,0xFFFFF000u);assert(!g.due(0xFFFFFFFFu,c) && g.due(0xFFFFF000u+5000u,c)); }
  std::puts("PASS: a call is declined only after ringing for 5 s; answered calls and other notifications untouched");
}
