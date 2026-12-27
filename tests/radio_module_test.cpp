#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "../firmware/RadioModule/FlashMap.h"
#include "../firmware/RadioModule/OutputHold.h"
#include "../firmware/IPhoneRemote/RadioDrive.h"
int main() {
  // Update A -> B with power loss at every point.
  SlotRecord blank;std::memset(&blank,0xFF,sizeof(blank));
  assert(newestRecord(blank,blank)==-1 && chooseSlot(nullptr).slot==0 && !chooseSlot(nullptr).markTried);
  SlotRecord a=makeRecord(4,0);a.tried=a.confirmed=0;
  SlotRecord b=makeRecord(5,1);
  assert(newestRecord(a,b)==1 && newestRecord(b,a)==0);
  for (size_t cut=0;cut<sizeof(uint32_t)*4;++cut) {  // record only partly written: the old program starts
    SlotRecord half=blank;std::memcpy(&half,&b,cut);assert(newestRecord(a,half)==0);
  }
  assert(chooseSlot(&a).slot==0);
  SlotChoice c=chooseSlot(&b);assert(c.slot==1 && c.markTried);
  b.tried=0;c=chooseSlot(&b);assert(c.slot==0 && !c.markTried);      // did not confirm: back to A
  b.confirmed=0;c=chooseSlot(&b);assert(c.slot==1 && !c.markTried);  // confirmed: stays
  assert(slotBootable(0,0x20040000,0x2B001) && !slotBootable(1,0x20040000,0x2B001) && !slotBootable(0,0x20040000,0x2B000) && !slotBootable(0,0xFFFFFFFF,0xFFFFFFFF));

  // One steady press while the knob moves: no opening of KEY2 between steps.
  PressQueue q;int up=0,down=0;uint32_t held=0,openedAt=0;RadioKey last=RadioKey::None;
  const auto at=[&](uint32_t t) {
    q.tick(t);const RadioKey k=q.output();
    if (k!=RadioKey::None) ++held;
    if (k!=last) {
      if (k!=RadioKey::None) { assert(last==RadioKey::None && (!openedAt || t-openedAt>=100));++(k==RadioKey::VolUp?up:down); }
      else openedAt=t;
      last=k;
    }
  };
  const auto run=[&](uint32_t from,uint32_t to) { for (uint32_t t=from;t<to;++t) at(t); };
  const auto fresh=[&] { q=PressQueue();up=down=0;held=openedAt=0;last=RadioKey::None; };
  q.add(1,10);run(10,1000);assert(up==1 && held==300 && q.idle());          // smallest move
  fresh();q.add(30,10);run(10,9000);assert(up==1 && held==6000 && q.idle()); // full turn at once
  fresh();for (uint32_t t=10;t<9000;++t) { if (t<4010 && (t-10)%250==0) q.add(1,t);at(t); }
  assert(up==1 && down==0 && held>=3750+300 && held<=3750+500 && q.idle());  // slow turn: still one press
  fresh();q.add(3,10);run(10,300);q.add(-6,300);run(300,3000);assert(up==1 && down==1 && q.idle());  // turned back
  fresh();q.add(5,10);q.add(-5,10);run(10,1000);assert(!up && !down);
  fresh();q.add(1000,10);assert(q.pending()==PressQueue::kMax);run(10,60);q.stop();assert(q.output()==RadioKey::None);run(60,2000);assert(up==1 && q.idle());
  fresh();const uint32_t wrap=0xFFFFFF00u;q.add(2,wrap);for (uint32_t i=0;i<1000;++i) at(wrap+i);assert(up==1 && held==400 && q.idle());
  assert(q.hold(RadioKey::VolDown,9000) && q.output()==RadioKey::VolDown);
  q.tick(13999);assert(q.output()==RadioKey::VolDown);q.tick(14000);assert(q.output()==RadioKey::None);

  // Keypad and module together, with a delay each way. All decisions are the keypad's.
  for (uint32_t delay:{15u,50u,90u}) {
    RadioDrive drive;int knob=0;const int full=16;LinkSender sender;LinkReceiver receiver;OutputHold out;sender.begin(0,0);
    LinkCommand inFlight{};uint32_t arrives=0,answers=0;bool toModule=false,toKeypad=false,linkUp=true;
    bool ringing=false;int held=0;int code=-1,opened=0,closed=0;uint32_t offAt=0,onAt=0,lastOn=0,shortestGap=99999;
    const auto step=[&](uint32_t t) {
      if (linkUp) { drive.follow(knob,full,t);sender.want(drive.tick(t,sender.released(),ringing,held)); }
      LinkCommand c;
      if (linkUp && sender.poll(t,c)) { inFlight=c;arrives=t+delay;toModule=true; }
      if (toModule && t>=arrives) {
        toModule=false;toKeypad=true;answers=t+delay;
        const LinkOutput o=LinkOutput::unpack(inFlight.output);
        if (receiver.fresh(inFlight.sequence) && inFlight.op==LinkOp::Output) assert(out.remote(o.ohms,o.key,t));
      }
      if (toKeypad && t>=answers) { toKeypad=false;sender.reply(inFlight.sequence,t); }
      out.tick(t);
      if (out.code()!=code) {
        assert(code<0 || out.code()<0);                        // never straight from one resistance to another
        if (out.code()>=0) { ++opened;onAt=t;if (offAt) shortestGap=t-offAt<shortestGap?t-offAt:shortestGap; }
        else { ++closed;offAt=t;lastOn=t-onAt; }
        code=out.code();
      }
    };
    uint32_t t=1;
    for (;t<5000;++t) { if (t>=500 && t<4500 && (t-500)%250==0) ++knob;step(t);if (t==4200) assert(opened==1 && closed==0 && out.code()==244); }
    for (;t<7000;++t) step(t);
    assert(opened==1 && closed==1 && lastOn>=3900 && lastOn<=4600);
    knob-=2;for (const uint32_t e=t+300;t<e;++t) step(t);
    knob+=5;for (const uint32_t e=t+3000;t<e;++t) step(t);
    assert(opened==3 && closed==3 && shortestGap>=100);
    drive.settings.up=8000;knob-=10;for (const uint32_t e=t+4000;t<e;++t) step(t);
    knob+=5;for (const uint32_t e=t+500;t<e;++t) step(t);
    assert(out.code()==key2Code(8000));                        // new value without touching the module
    drive.stop();for (const uint32_t e=t+400;t<e;++t) step(t);
    assert(out.code()<0);
    drive.test(69000,t);for (const uint32_t e=t+20000;t<e;++t) step(t);
    assert(out.code()==key2Code(69000));
    drive.stop();for (const uint32_t e=t+400;t<e;++t) step(t);
    // A call in the middle of a turn: its own resistance, then the rest of the turn.
    knob+=5;for (const uint32_t e=t+400;t<e;++t) step(t);
    assert(out.code()==key2Code(8000));
    ringing=true;for (const uint32_t e=t+700;t<e;++t) step(t);
    for (const uint32_t e=t+4000;t<e;++t) { step(t);assert(out.code()==key2Code(33000)); }
    ringing=false;for (const uint32_t e=t+700;t<e;++t) step(t);
    assert(out.code()==key2Code(8000) && shortestGap>=100);
    for (const uint32_t e=t+2000;t<e;++t) step(t);
    assert(out.code()<0);
    ringing=true;for (const uint32_t e=t+59000;t<e;++t) step(t);
    assert(out.code()==key2Code(33000));for (const uint32_t e=t+2000;t<e;++t) step(t);
    assert(out.code()<0);ringing=false;                        // the end of the call was never reported
    for (int key=1;key<=3;++key) {                             // long press in the middle of a turn, then a call
      knob+=key==2?-3:3;for (const uint32_t e=t+300;t<e;++t) step(t);
      held=key;for (const uint32_t e=t+700;t<e;++t) step(t);
      for (const uint32_t e=t+2000;t<e;++t) { step(t);assert(out.code()==key2Code(drive.settings.keys[key-1])); }
      ringing=true;for (const uint32_t e=t+700;t<e;++t) step(t);
      assert(out.code()==key2Code(33000));ringing=false;held=0;
      for (const uint32_t e=t+2500;t<e;++t) step(t);
      assert(out.code()<0 && drive.pending()==0 && shortestGap>=100);
    }
    drive.settings.call=0;ringing=true;for (const uint32_t e=t+1000;t<e;++t) step(t);
    assert(out.code()<0);ringing=false;
    drive.test(69000,t);for (const uint32_t e=t+2000;t<e;++t) step(t);
    linkUp=false;for (const uint32_t e=t+1200;t<e;++t) step(t);
    assert(out.code()<0);                                      // keypad silent: KEY2 opens by itself
  }
  // Radio volume follows the knob after a connection; the radio moves one step per 200 ms of holding.
  {
    RadioDrive d;const int full=30;int vol=22,knob=8;uint32_t t=1,upMs=0,downMs=0;bool ring=false;
    const auto go=[&](uint32_t ms) {
      for (const uint32_t e=t+ms;t<e;++t) {
        d.follow(knob,full,t);const LinkOutput o=d.tick(t,true,ring);
        upMs=o.key==RadioKey::VolUp?upMs+1:0;downMs=o.key==RadioKey::VolDown?downMs+1:0;
        if (upMs%200==100) vol=vol<full?vol+1:full;
        if (downMs%200==100) vol=vol>0?vol-1:0;
      }
    };
    const auto near=[&] { const int d=vol-radioPresses(0,knob,full);return d>=0 && d<=2; };  // the last hold is a little longer
    d.linked(false,t);go(2900);assert(vol==22 && d.syncing());
    go(8000);assert(vol<6);go(8000);assert(near() && !d.syncing());
    const int before=vol;d.unlinked();knob=10;t+=5000;int lowest=99;
    d.linked(true,t);for (int i=0;i<4000;++i) { go(1);lowest=vol<lowest?vol:lowest; }
    assert(lowest==before && vol>before);                      // out of range for a moment: only the difference
    d.unlinked();d.linked(false,t);go(5000);assert(d.syncing());
    d.unlinked();d.linked(true,t);assert(d.syncing());         // lost halfway: from the start
    go(6000);ring=true;go(5000);ring=false;knob=4;go(12000);assert(near() && !d.syncing());  // call and turn meanwhile
    d.sync(t);go(4000);d.stop();go(5000);assert(!d.syncing() && d.pending()==0);
    RadioDrive late;late.linked(false,1);for (uint32_t i=1;i<9000;++i) { late.follow(-1,full,i);assert(!late.tick(i,true).ohms); }  // no knob reading yet
  }
  OutputHold o;assert(!o.remote(1000,RadioKey::VolUp,1) && o.code()<0 && !o.remote(163830,RadioKey::VolUp,1));
  assert(o.test(69000,1) && o.remote(4870,RadioKey::VolUp,2) && o.code()==key2Code(69000));
  o.tick(600000);assert(o.testing());o.tick(600001);assert(o.code()<0 && !o.testing());
  DriveSettings bad;bad.up=4000;assert(!bad.valid());bad=DriveSettings();bad.down=bad.up;assert(!bad.valid());bad=DriveSettings();bad.times.step=0;assert(!bad.valid());bad=DriveSettings();bad.call=bad.down;assert(!bad.valid());bad.call=0;assert(bad.valid());bad.keys[1]=bad.keys[0];assert(!bad.valid());bad.keys[0]=bad.keys[1]=0;assert(bad.valid());bad.up=0;assert(!bad.valid());
  std::puts("PASS: slot choice after power loss, one steady press while turning, keypad decides the resistance, call and long press resistance, radio volume set to the knob, silence releases it");
}
