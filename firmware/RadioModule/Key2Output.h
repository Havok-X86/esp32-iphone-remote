#pragma once
#include <Arduino.h>
#include <SPI.h>
#include "Key2Volume.h"
// MCP42100 on SPI: CS=D3, SCK=D8, SI=D10. The chip cannot answer, so a missing
// or wrongly wired board is not detected.
class Key2Output {
  static constexpr uint8_t kCs=D3;
  int shown_=-1;  // -1 = open
  static void send(uint16_t frame) {
    SPI.beginTransaction(SPISettings(1000000,MSBFIRST,SPI_MODE0));
    digitalWrite(kCs,LOW);SPI.transfer(uint8_t(frame>>8));SPI.transfer(uint8_t(frame));digitalWrite(kCs,HIGH);
    SPI.endTransaction();
  }
public:
  // First thing after power-on: open both potentiometers = no button pressed.
  void begin() {
    digitalWrite(kCs,HIGH);pinMode(kCs,OUTPUT);digitalWrite(kCs,HIGH);
    SPI.begin();send(kPotsReleased);
  }
  int shown() const { return shown_; }
  bool set(int code) {
    if (code==shown_) return false;
    // Write commands leave shutdown and set the value in one step.
    send(key2Frame(code));shown_=code;return true;
  }
  // Repeated while idle: the potentiometer may get power later than this board.
  void refresh() { if (shown_<0) send(kPotsReleased); }
};
