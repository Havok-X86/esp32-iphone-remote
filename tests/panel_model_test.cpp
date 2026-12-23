#include <cassert>
#include <cstdio>
#include "../firmware/IPhoneRemote/PanelModel.h"
int main() {
  PanelModel model;
  assert(model.update(0,1024,0).count == 0);
  assert(model.update(1,1024,10).count == 0);
  assert(model.update(0,1024,20).count == 0);
  assert(model.update(1,1024,25).count == 0);
  assert(model.update(1,1024,54).count == 0);
  const auto pressed=model.update(1,1024,55);
  assert(pressed.count==1 && pressed.events[0].kind==PanelEventKind::Switch);
  assert(pressed.events[0].channel==0 && pressed.events[0].value==1);
  assert(model.switchMask()==1);
  assert(model.update(7,1024,56).count==0);
  assert(model.update(7,1024,86).count==2);
  assert(model.switchMask()==7);
  assert(model.update(0,1024,100).count==0);
  assert(model.update(0,1024,130).count==3);
  assert(model.switchMask()==0);
  PanelModel alreadyOn;
  assert(alreadyOn.update(7,1024,0).count==0);
  assert(alreadyOn.switchMask()==7);
  PanelModel wrap;
  wrap.update(0,1024,0xFFFFFFE0u);
  wrap.update(1,1024,0xFFFFFFF0u);
  assert(wrap.update(1,1024,14).count==1);
  PanelModel pot;
  assert(pot.update(0,2048,0).count==0);
  assert(pot.potFiltered()==2048);
  for (uint32_t i=1;i<=8;++i) assert(pot.update(0,2056,i*5).count==0);
  for (uint32_t i=9;i<=16;++i) pot.update(0,3072,i*5);
  assert(pot.potFiltered()==3072);
  for (uint32_t i=17;i<=24;++i) pot.update(0,65535,i*5);
  assert(pot.potRaw()==4095 && pot.potFiltered()==4095 && pot.potPercent()==100);
  for (uint32_t i=25;i<=32;++i) pot.update(0,0,i*5);
  assert(pot.potFiltered()==0 && pot.potPercent()==0);
  PanelModel combined;
  combined.update(0,0,0);
  combined.update(7,4095,10);
  assert(combined.update(7,4095,40).count==4);
  std::puts("PASS: three switches/debounce/startup/wrap; eight-sample ADC filter, deadband, clamps and full event capacity");
}
