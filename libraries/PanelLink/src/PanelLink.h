#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
// Keypad -> radio-module protocol. Pure logic, tested on the host.
enum class RadioKey : uint8_t { None=0, VolUp=1, VolDown=2, Mute=3 };
enum class LinkType : uint8_t { Command=1, Ack=2 };
enum class LinkStatus : uint8_t { None=0, Accepted=1, Busy=2, OutputDisabled=3 };
struct __attribute__((packed)) LinkPacket {
  uint32_t magic;
  uint8_t version;
  LinkType type;
  RadioKey key;
  LinkStatus status;
  uint32_t session;   // random per keypad boot
  uint32_t sequence;
};
static_assert(sizeof(LinkPacket)==16,"Packet layout is shared by both boards");
inline constexpr uint32_t kLinkMagic=0x4B365243;
inline constexpr uint8_t kLinkVersion=1;

inline RadioKey radioKeyFromName(const char *name) {
  if (!name) return RadioKey::None;
  if (!std::strcmp(name,"volup")) return RadioKey::VolUp;
  if (!std::strcmp(name,"voldown")) return RadioKey::VolDown;
  if (!std::strcmp(name,"mute")) return RadioKey::Mute;
  return RadioKey::None;
}
inline const char *radioKeyName(RadioKey key) {
  switch (key) {
    case RadioKey::VolUp: return "volup";
    case RadioKey::VolDown: return "voldown";
    case RadioKey::Mute: return "mute";
    default: return "none";
  }
}
inline bool parsePacket(const uint8_t *data,size_t length,LinkPacket &out) {
  if (!data || length!=sizeof(LinkPacket)) return false;
  LinkPacket p;std::memcpy(&p,data,sizeof(p));
  if (p.magic!=kLinkMagic || p.version!=kLinkVersion) return false;
  if (p.type!=LinkType::Command && p.type!=LinkType::Ack) return false;
  if (p.key<RadioKey::VolUp || p.key>RadioKey::Mute) return false;
  out=p;return true;
}
// Strict AA:BB:CC:DD:EE:FF; rejects zero and multicast/broadcast addresses.
inline bool parseMac(const char *text,uint8_t (&mac)[6]) {
  if (!text || std::strlen(text)!=17) return false;
  uint8_t value[6]={};
  for (size_t i=0;i<17;++i) {
    const char c=text[i];
    if (i%3==2) { if (c!=':') return false;continue; }
    int digit;
    if (c>='0'&&c<='9') digit=c-'0';
    else if (c>='a'&&c<='f') digit=c-'a'+10;
    else if (c>='A'&&c<='F') digit=c-'A'+10;
    else return false;
    value[i/3]=uint8_t(value[i/3]*16+digit);
  }
  bool zero=true;for (auto b:value) if (b) zero=false;
  if (zero || (value[0]&1)) return false;
  std::memcpy(mac,value,6);return true;
}

enum class TxEvent { None, Send, Done, Failed };
// One command in flight. A retry reuses its sequence number, so a lost
// acknowledgement can never change the volume twice.
class LinkSender {
  LinkPacket packet_{};
  bool active_=false;
  LinkStatus result_=LinkStatus::None;
  uint8_t attempts_=0;
  uint32_t started_=0,nextAt_=0,sequence_=0,session_=0;
public:
  static constexpr uint32_t ackTimeoutMs=60,busyRetryMs=40,deadlineMs=1500;
  static constexpr uint8_t maxAttempts=5;
  void begin(uint32_t session) { session_=session; }
  bool active() const { return active_; }
  const LinkPacket &packet() const { return packet_; }
  LinkStatus result() const { return result_; }  // None after Failed = no reply
  bool start(RadioKey key,uint32_t now) {
    if (active_ || key==RadioKey::None) return false;
    packet_={kLinkMagic,kLinkVersion,LinkType::Command,key,LinkStatus::None,session_,++sequence_};
    active_=true;result_=LinkStatus::None;attempts_=0;started_=nextAt_=now;return true;
  }
  void onAck(const LinkPacket &ack,uint32_t now) {
    if (!active_ || ack.type!=LinkType::Ack || ack.session!=packet_.session || ack.sequence!=packet_.sequence) return;
    if (ack.status==LinkStatus::Busy) { attempts_=0;nextAt_=now+busyRetryMs; }
    else if (ack.status==LinkStatus::Accepted || ack.status==LinkStatus::OutputDisabled) result_=ack.status;
  }
  TxEvent poll(uint32_t now) {
    if (!active_) return TxEvent::None;
    if (result_!=LinkStatus::None) { active_=false;return result_==LinkStatus::Accepted?TxEvent::Done:TxEvent::Failed; }
    if (int32_t(now-nextAt_)<0) return TxEvent::None;
    if (attempts_>=maxAttempts || uint32_t(now-started_)>=deadlineMs) { active_=false;return TxEvent::Failed; }
    ++attempts_;nextAt_=now+ackTimeoutMs;return TxEvent::Send;
  }
};
class LinkReceiver {
  bool have_=false;
  uint32_t session_=0,sequence_=0;
public:
  bool duplicate(const LinkPacket &p) const { return have_ && p.session==session_ && p.sequence==sequence_; }
  void accepted(const LinkPacket &p) { have_=true;session_=p.session;sequence_=p.sequence; }
  static LinkPacket ack(const LinkPacket &p,LinkStatus status) { LinkPacket a=p;a.type=LinkType::Ack;a.status=status;return a; }
};
