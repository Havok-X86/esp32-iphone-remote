#include <cassert>
#include <cstdio>
#include <cstdlib>
#include "../firmware/IPhoneRemote/LampEffects.h"
int main() {
  assert(lampDuty(0)==0 && lampDuty(255)==kLampDutyMax);
  for (int i=1;i<256;++i) assert(lampDuty(uint8_t(i))>=lampDuty(uint8_t(i-1)));
  LampEffects e;
  assert(e.active() && !e.update(false,0));
  for (uint32_t k=0;k<6;++k) for (size_t i=0;i<3;++i) assert(e.level(i,k*600)==(k%3==i?255:0));  // only one lamp at each peak
  for (uint32_t t=5;t<5400;t+=5) for (size_t i=0;i<3;++i) assert(std::abs(int(e.level(i,t))-int(e.level(i,t-5)))<=4);  // smooth, also at the wrap
  assert(e.update(true,5000));
  int rises=0;bool last=true;
  for (uint32_t t=5000;t<6200;t+=10) {
    assert(!e.update(true,t) && e.active());
    const bool on=e.level(0,t)==255;
    assert(e.level(0,t)==e.level(1,t) && e.level(1,t)==e.level(2,t) && (on||e.level(0,t)==0));
    if (on&&!last) ++rises;
    last=on;
  }
  assert(rises==3 && last);
  assert(e.update(true,6200) && !e.active() && !e.update(true,99999));
  assert(e.update(false,100000) && e.level(0,100000)==255 && e.level(1,100000)==0);  // restarts at lamp 1
  assert(e.update(true,100100) && e.update(false,100200) && e.active());  // drop during blink
  LampEffects w;w.update(true,0xFFFFFF00u);assert(!w.update(true,100) && w.update(true,1000));  // clock wrap
  assert(PressFade::level(0)==255 && PressFade::level(700)==255 && PressFade::level(99999)==255);
  assert(PressFade::level(350)>=85 && PressFade::level(350)<=92);
  for (uint32_t t=5;t<=700;t+=5) assert(std::abs(int(PressFade::level(t))-int(PressFade::level(t-5)))<=5);
  for (uint32_t t=0;t<700;t+=7) assert(PressFade::level(PressFade::restart(t))==PressFade::level(t) && PressFade::restart(t)<=350);
  // Volume bar: thirds of 100 %.
  for (int n=0;n<=48;n+=16) for (size_t i=0;i<3;++i) assert(VolumeGauge::target(i,n,48)==(int(i)<n/16?255:0));
  assert(VolumeGauge::target(0,8,16)==255 && VolumeGauge::target(1,8,16)==127 && VolumeGauge::target(2,8,16)==0);
  for (int n=1;n<=16;++n) for (size_t i=0;i<3;++i) assert(VolumeGauge::target(i,n,16)>=VolumeGauge::target(i,n-1,16));
  VolumeGauge g;assert(!g.active());
  const uint32_t start=0xFFFFFE00u;  // runs across the clock wrap
  g.show(8,start);
  int previous[3]={255,255,255};uint32_t ended=0;
  for (uint32_t t=0;t<=3500;t+=5) {
    if (t==1000) g.show(4,start+t);  // turning again extends the display
    g.update(start+t,16);
    for (size_t i=0;i<3;++i) { assert(std::abs(int(g.level(i))-previous[i])<=15);previous[i]=g.level(i); }
    if (t==995) assert(g.level(0)==255 && std::abs(int(g.level(1))-127)<=1 && g.level(2)==0);
    if (t==2495) assert(std::abs(int(g.level(0))-191)<=1 && g.level(1)==0 && g.level(2)==0);
    if (g.active()) ended=t;
  }
  assert(!g.active() && ended>=2500 && ended<3200 && g.level(0)==255 && g.level(2)==255);
  g.show(0,9000);g.cancel();assert(!g.active());
  std::puts("PASS: volume bar in thirds, smooth idle glide, soft key dip, three connection blinks and steady light");
}
