#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "../firmware/RadioModule/Key1Volume.h"
#include "../firmware/RadioModule/KeyPress.h"
int main() {
  assert(key1Frame(RadioKey::VolUp)==0x11F4 && key1Frame(RadioKey::VolDown)==0x11DA);
  assert(key1Frame(RadioKey::None)==kKey1Released && key1Frame(RadioKey::Mute)==kKey1Released);
  assert(key1Ohms(kCodeVolUp)>4700 && key1Ohms(kCodeVolUp)<5000);
  assert(key1Ohms(kCodeVolDown)>14800 && key1Ohms(kCodeVolDown)<15300);
  // Lowest resistance of a -30 % part at 3.3 V stays within the 1 mA limit.
  const double worst=0.7*kPotOhms*(256-kCodeVolUp)/256;
  assert(3.3/worst<=0.00101);
  // Far enough apart that the radio can tell them from each other and from 50 kOhm.
  assert(key1Ohms(kCodeVolDown)>2*key1Ohms(kCodeVolUp) && key1Ohms(128)>3*key1Ohms(kCodeVolDown));
  for (int steps : {10,16,30,40,63}) {
    int sum=0;
    for (int level=0;level<16;++level) {
      const int up=radioPresses(level,level+1,steps);
      assert(up>=0 && up==-radioPresses(level+1,level,steps));
      sum+=up;
    }
    assert(sum==steps && radioPresses(0,16,steps)==steps && radioPresses(7,7,steps)==0);
  }
  // Whatever the radio starts at, fully down then fully up lines it up with the knob.
  for (int start=0;start<=30;++start) for (int knob=0;knob<=16;++knob) {
    int volume=start;
    const auto turn=[&](int from,int to) { volume+=radioPresses(from,to,30);volume=volume<0?0:volume>30?30:volume; };
    turn(knob,0);turn(0,16);assert(volume==30);
    turn(16,0);assert(volume==0);
  }
  KeyPress press;  // one press: resistance, then open again before the next one
  assert(press.start(RadioKey::VolUp,0) && key1Frame(press.output())==0x11F4);
  assert(!press.start(RadioKey::VolUp,50));
  press.tick(100);assert(key1Frame(press.output())==kKey1Released && press.busy());
  press.tick(200);assert(!press.busy() && press.start(RadioKey::VolDown,200));
  std::puts("PASS: KEY1 resistances, 1 mA limit, full knob turn covers the radio scale");
}
