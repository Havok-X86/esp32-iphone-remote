#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "Sha256.h"
// Keypad (BLE central) -> radio module (BLE peripheral). Pure logic, tested on the host.
// Both boards hold one 16-byte key, written over USB by pair_module.py. The module
// picks a random nonce at every start; every command carries a growing sequence
// number and a tag, so a stranger can neither send nor replay commands.
#define LINK_UUID(n) "7a1c010" #n "-5b0e-4c36-9d2f-c6b4e1a0f001"
#define LINK_SERVICE LINK_UUID(1)
#define LINK_SESSION LINK_UUID(2)  // read: LinkSession
#define LINK_COMMAND LINK_UUID(3)  // write: LinkCommand
#define LINK_STATE   LINK_UUID(4)  // notify: LinkState
inline constexpr uint8_t kLinkVersion=2;
inline constexpr size_t kLinkKeySize=16,kLinkTagSize=8;

enum class RadioKey : uint8_t { None=0, VolUp=1, VolDown=2 };
// Ping asks for the state. Output: the resistance between KEY2 and GND, 0 = open.
// The keypad decides everything; the module only checks the range, and opens KEY2
// after 1 s without a new Output. 2-4 were used by module 1.0.x.
enum class LinkOp : uint8_t { Ping=1, Output=5 };
struct LinkOutput {
  uint32_t ohms=0;RadioKey key=RadioKey::None;  // key: only for the lights and the log
  uint16_t pack() const { return uint16_t(ohms/10>0x3FFF?0x3FFF:ohms/10)|uint16_t(uint16_t(key)<<14); }
  static LinkOutput unpack(uint16_t v) { return {uint32_t(v&0x3FFF)*10,(v>>14)<=2?RadioKey(v>>14):RadioKey::None}; }
};
struct __attribute__((packed)) LinkSession { uint8_t nonce[16];uint32_t lastSequence; };
struct __attribute__((packed)) LinkCommand {
  uint8_t version;LinkOp op;uint16_t output;uint32_t sequence;uint8_t tag[kLinkTagSize];
};
struct __attribute__((packed)) LinkState {
  uint8_t version;RadioKey pressed;uint8_t reserved;uint8_t updating;uint32_t sequence;uint8_t tag[kLinkTagSize];
};
static_assert(sizeof(LinkSession)==20 && sizeof(LinkCommand)==16 && sizeof(LinkState)==16,"Fits the smallest BLE packet");

inline const char *radioKeyName(RadioKey key) { return key==RadioKey::VolUp?"volup":key==RadioKey::VolDown?"voldown":"none"; }
inline int hexDigit(char c) { return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1; }
// Exactly 32 hex digits; an all-zero key is rejected.
inline bool parseLinkKey(const char *text,uint8_t (&out)[kLinkKeySize]) {
  if (!text || std::strlen(text)!=2*kLinkKeySize) return false;
  uint8_t value[kLinkKeySize],any=0;
  for (size_t i=0;i<kLinkKeySize;++i) {
    const int high=hexDigit(text[2*i]),low=hexDigit(text[2*i+1]);
    if (high<0 || low<0) return false;
    any|=value[i]=uint8_t(high*16+low);
  }
  if (!any) return false;
  std::memcpy(out,value,sizeof(value));return true;
}
// direction separates commands from states, so neither can stand in for the other.
inline void linkTag(const uint8_t (&key)[kLinkKeySize],const uint8_t (&nonce)[16],char direction,const void *body,uint8_t (&tag)[kLinkTagSize]) {
  HmacSha256 mac(key,kLinkKeySize);
  mac.add(&direction,1);mac.add(nonce,sizeof(nonce));mac.add(body,8);
  uint8_t full[32];mac.finish(full);std::memcpy(tag,full,kLinkTagSize);
}
template<class Packet> void linkSign(Packet &p,char direction,const uint8_t (&key)[kLinkKeySize],const uint8_t (&nonce)[16]) {
  p.version=kLinkVersion;
  uint8_t tag[kLinkTagSize];linkTag(key,nonce,direction,&p,tag);std::memcpy(p.tag,tag,sizeof(tag));
}
template<class Packet> bool linkOpen(const uint8_t *data,size_t length,char direction,const uint8_t (&key)[kLinkKeySize],const uint8_t (&nonce)[16],Packet &out) {
  if (!data || length!=sizeof(Packet)) return false;
  Packet p;std::memcpy(&p,data,sizeof(p));
  if (p.version!=kLinkVersion) return false;
  uint8_t tag[kLinkTagSize],difference=0;linkTag(key,nonce,direction,&p,tag);
  for (size_t i=0;i<kLinkTagSize;++i) difference|=uint8_t(tag[i]^p.tag[i]);
  if (difference) return false;
  out=p;return true;
}

// Signed number of presses when the knob goes from one of its 16 steps to
// another, so a full turn covers the whole scale of the radio. The radio does
// not report its volume; turning fully down, then fully up lines both up.
inline constexpr int radioPresses(int from,int to,int radioSteps,int knobSteps=16) {
  return (to*radioSteps+knobSteps/2)/knobSteps-(from*radioSteps+knobSteps/2)/knobSteps;
}

// Keypad side. One command in flight; a repeat keeps its number. Only the newest
// wanted output is sent, and it is renewed so the module keeps showing it.
class LinkSender {
  uint32_t sequence_=0,sentAt_=0,lastReply_=0;
  LinkCommand command_{};
  bool active_=false,started_=false;
  uint16_t want_=0,shown_=0;
public:
  static constexpr uint32_t kRepeatMs=300,kRenewMs=300,kPingMs=1000,kLostMs=3000;
  void begin(uint32_t lastSequence,uint32_t now) { *this=LinkSender();sequence_=lastSequence;lastReply_=now; }
  void want(LinkOutput output) { want_=output.pack(); }
  bool released() const { return !shown_ && !(active_ && command_.output); }  // confirmed by the module
  // True when out must be signed and sent now.
  bool poll(uint32_t now,LinkCommand &out) {
    const uint32_t age=now-sentAt_;
    if (active_) {
      if (age<kRepeatMs) return false;
    } else {
      if (want_!=shown_ || (want_ && age>=kRenewMs)) { command_.op=LinkOp::Output;command_.output=want_; }
      else if (!started_ || age>=kPingMs) { command_.op=LinkOp::Ping;command_.output=0; }
      else return false;
      command_.sequence=++sequence_;active_=started_=true;
    }
    sentAt_=now;out=command_;return true;
  }
  // Only for a state whose tag is valid.
  void reply(uint32_t sequence,uint32_t now) {
    if (sequence!=command_.sequence) return;
    if (active_ && command_.op==LinkOp::Output) shown_=command_.output;
    active_=false;lastReply_=now;
  }
  bool lost(uint32_t now) const { return uint32_t(now-lastReply_)>=kLostMs; }
};
// Module side: a repeated or replayed command is answered but not executed.
class LinkReceiver {
  uint32_t last_=0;
public:
  uint32_t last() const { return last_; }
  bool fresh(uint32_t sequence) { if (sequence<=last_) return false;last_=sequence;return true; }
};
