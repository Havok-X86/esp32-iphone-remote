#include <cassert>
#include <cstdio>
#include <string>
#include "PanelLink.h"
static std::string hex(const uint8_t (&d)[32]) { char t[65];for (int i=0;i<32;++i) std::snprintf(t+2*i,3,"%02x",d[i]);return t; }
int main() {
  uint8_t d[32];
  Sha256::of("abc",3,d);assert(hex(d)=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  Sha256::of("",0,d);assert(hex(d)=="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  { Sha256 s;const std::string part(1000,'a');for (int i=0;i<1000;++i) s.add(part.data(),part.size());s.finish(d); }
  assert(hex(d)=="cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
  { HmacSha256 m(reinterpret_cast<const uint8_t*>("Jefe"),4);m.add("what do ya want for nothing?",28);m.finish(d); }  // RFC 4231, case 2
  assert(hex(d)=="5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");

  uint8_t key[16],other[16];
  assert(parseLinkKey("000102030405060708090a0B0C0D0E0F",key) && key[11]==11);
  assert(!parseLinkKey("00000000000000000000000000000000",other) && !parseLinkKey("0102",other) && !parseLinkKey("zz0102030405060708090a0B0C0D0E0F",other) && !parseLinkKey(nullptr,other));
  assert(parseLinkKey("ff0102030405060708090a0b0c0d0e0f",other));
  uint8_t nonce[16]={1,2,3},later[16]={9};
  LinkCommand c{};c.op=LinkOp::Output;c.output=0x4321;c.sequence=7;linkSign(c,'C',key,nonce);
  LinkCommand got;const auto bytes=reinterpret_cast<uint8_t*>(&c);
  assert(linkOpen(bytes,sizeof(c),'C',key,nonce,got) && got.output==0x4321 && got.sequence==7);
  assert(!linkOpen(bytes,sizeof(c),'C',other,nonce,got));   // stranger
  assert(!linkOpen(bytes,sizeof(c),'C',key,later,got));     // recorded before a restart
  assert(!linkOpen(bytes,sizeof(c),'S',key,nonce,got));     // command posing as a state
  assert(!linkOpen(bytes,sizeof(c)-1,'C',key,nonce,got));
  for (size_t i=0;i<sizeof(c);++i) { bytes[i]^=1;assert(!linkOpen(bytes,sizeof(c),'C',key,nonce,got));bytes[i]^=1; }
  LinkReceiver receiver;
  assert(receiver.fresh(1) && !receiver.fresh(1) && receiver.fresh(5) && !receiver.fresh(4) && !receiver.fresh(0));

  for (uint32_t ohms=0;ohms<=100000;ohms+=10) for (RadioKey k:{RadioKey::None,RadioKey::VolUp,RadioKey::VolDown}) {
    const LinkOutput o=LinkOutput::unpack(LinkOutput{ohms,k}.pack());assert(o.ohms==ohms && o.key==k);
  }
  assert(LinkOutput::unpack(0xFFFF).key==RadioKey::None);
  const LinkOutput open{},up{4870,RadioKey::VolUp},down{15000,RadioKey::VolDown};
  LinkSender s;s.begin(40,1000);
  assert(s.poll(1000,c) && c.op==LinkOp::Ping && c.sequence==41 && s.released());
  s.want(up);assert(!s.poll(1100,c));                        // one command in flight
  s.reply(40,1100);assert(!s.poll(1101,c));                  // answer to something else
  s.reply(41,1110);assert(s.poll(1110,c) && c.op==LinkOp::Output && c.output==up.pack() && c.sequence==42 && !s.released());
  s.want(down);assert(!s.poll(1409,c) && s.poll(1410,c) && c.sequence==42 && c.output==up.pack());  // repeat: same number, same content
  s.reply(42,1420);assert(s.poll(1420,c) && c.sequence==43 && c.output==down.pack());s.reply(43,1450);
  assert(!s.poll(1719,c) && s.poll(1720,c) && c.sequence==44 && c.output==down.pack());s.reply(44,1740);  // renewed
  s.want(open);assert(s.poll(1741,c) && c.output==0 && !s.released());s.reply(45,1760);assert(s.released());
  assert(!s.poll(2740,c) && s.poll(2741,c) && c.op==LinkOp::Ping);
  assert(!s.lost(4759) && s.lost(4760));
  s.reply(c.sequence,5430);assert(!s.lost(5430));
  s.want(up);s.begin(0,9000);assert(s.poll(9000,c) && c.op==LinkOp::Ping && c.sequence==1);  // orders from before are dropped
  std::puts("PASS: SHA-256/HMAC vectors, signed commands, no replay, output renewed and released");
}
