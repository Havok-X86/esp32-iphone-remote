#pragma once
#include <cstdint>
#include "PanelLink.h"
#include "Key2Volume.h"
// What KEY2 shows now. The keypad decides; this board only checks the range and
// opens KEY2 when the keypad stops renewing the order.
class OutputHold {
  int code_=-1;                  // -1 = open
  RadioKey key_=RadioKey::None;  // only for the lights and the log
  bool testing_=false;
  uint32_t since_=0;
public:
  static constexpr uint32_t kRemoteMs=1000,kTestMs=600000;
  int code() const { return code_; }
  RadioKey key() const { return key_; }
  bool testing() const { return testing_; }
  void stop() { code_=-1;key_=RadioKey::None;testing_=false; }
  // ohms 0 = open. False: refused, KEY2 stays open. A meter test over USB goes first.
  bool remote(uint32_t ohms,RadioKey key,uint32_t now) {
    if (testing_) return true;
    const int code=ohms?key2Code(ohms):-1;
    if (code<0) { stop();return !ohms; }
    code_=code;key_=key;since_=now;return true;
  }
  bool test(uint32_t ohms,uint32_t now) {
    const int code=key2Code(ohms);if (code<0) return false;
    code_=code;key_=RadioKey::None;testing_=true;since_=now;return true;
  }
  void tick(uint32_t now) { if (code_>=0 && uint32_t(now-since_)>=(testing_?kTestMs:kRemoteMs)) stop(); }
};
