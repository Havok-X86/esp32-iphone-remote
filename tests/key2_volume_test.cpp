#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "../firmware/RadioModule/Key2Volume.h"
#include "../firmware/IPhoneRemote/RadioDrive.h"
int main() {
  assert(key2Frame(244)==0x11F4 && key2Frame(218)==0x11DA && key2Frame(0)==0x1100);
  assert(key2Frame(-1)==kKey2Released && key2Frame(kCodeMax+1)==kKey2Released);
  const DriveSettings d;assert(d.valid() && key2Code(d.up)==244 && key2Code(d.down)==218);
  // Lowest resistance of a -30 % part at 3.3 V stays within the 1 mA limit.
  const double worst=0.7*kPotOhms*(256-kCodeMax)/256;
  assert(3.3/worst<=0.00101);
  assert(key2Code(DriveSettings::kMinOhms)==kCodeMax && key2Code(DriveSettings::kMinOhms-10)==-1 && key2Code(DriveSettings::kMaxOhms)==0);
  assert(key2Code(67000)==85 && key2Ohms(85)>66500 && key2Ohms(85)<67500);
  assert(key2Code(4000)==-1 && key2Code(0)==-1 && key2Code(100176)==-1 && key2Code(4000000000u)==-1);
  for (uint32_t ohms=key2Ohms(kCodeMax);ohms<=key2Ohms(0);ohms+=97) {
    const int code=key2Code(ohms),error=int(key2Ohms(uint8_t(code)))-int(ohms);
    assert(code>=0 && code<=kCodeMax && error<=200 && error>=-200);
  }
  // Far enough apart that the radio can tell them from each other.
  assert(d.down>2*d.up);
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
  std::puts("PASS: KEY2 resistances, 1 mA limit, full knob turn covers the radio scale");
}
