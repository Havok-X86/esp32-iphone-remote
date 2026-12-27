#include <cassert>
#include <cstdio>
#include "../firmware/IPhoneRemote/KeyHold.h"
int main() {
  for (int sw=1;sw<=3;++sw) {
    KeyHold k;k.change(sw,true,100);k.update(400,7);assert(!k.takeClick() && !k.held());  // click: only on release
    k.change(sw,false,400);assert(k.takeClick()==sw && !k.takeClick());k.update(5000,7);assert(!k.held());
    k.change(sw,true,6000);k.update(6599,7);assert(!k.held());k.update(6600,7);assert(k.held()==sw);
    k.update(20000,7);assert(k.held()==sw);k.change(sw,false,20000);k.update(20001,7);
    assert(!k.held() && !k.takeClick());                                  // long press: nothing for the iPhone
    k.change(sw,true,30000);k.update(30600,7);k.change(sw,false,30610);k.update(31099,7);assert(k.held()==sw);
    k.update(31100,7);assert(!k.held() && !k.takeClick());                // shortest long press
    k.change(sw,true,40000);k.update(40600,0);assert(!k.held() && k.takeClick()==sw);  // no module: one click
    k.change(sw,false,45000);k.update(45001,7);assert(!k.takeClick() && !k.held());
    k.change(sw,true,50000);k.update(50600,7);k.update(50700,0);assert(!k.held());     // module lost while held
    k.update(50800,7);k.change(sw,false,51000);assert(!k.held() && !k.takeClick());
  }
  KeyHold k;k.change(1,true,0);k.update(600,7);k.change(2,true,700);k.change(2,false,800);
  assert(k.held()==1 && k.takeClick()==2);                                // a click next to a long press
  k.change(3,true,900);k.update(1500,7);assert(k.held()==1);k.change(1,false,1600);k.change(3,false,1700);k.update(1700,7);assert(!k.held() && !k.takeClick());
  k.change(1,true,0xFFFFFF00u);k.update(0x157,7);assert(!k.held());k.update(0x158,7);assert(k.held()==1);
  std::puts("PASS: click on release goes to the iPhone, long press to the module, no module = click");
}
