#pragma once
#include <cstdint>
#include "PanelLink.h"
// Radio volume as resistance on KEY1, made by an MCP42100 (2 x 100 kOhm).
// KEY1 -> PA0, PW0 + PB0 -> GND. Shutdown opens PA0 = no button pressed.
// Pure logic, tested on the host. SPI mode 0, 16 bits per frame, MSB first.
inline constexpr uint16_t kKey1Released=0x2100;     // shut down potentiometer 0
inline constexpr uint16_t kPotsReleased=0x2300;     // both, send first after power-on
inline constexpr uint8_t kCodeVolUp=244,kCodeVolDown=218;  // about 4.9 and 15 kOhm
inline constexpr uint32_t kPotOhms=100000,kWiperOhms=175;  // nominal, +-30 %

inline constexpr uint32_t key1Ohms(uint8_t code) { return kPotOhms*(256u-code)/256u+kWiperOhms; }
// Anything but the two volume keys leaves KEY1 open.
inline constexpr uint16_t key1Frame(RadioKey key) {
  return key==RadioKey::VolUp?uint16_t(0x1100|kCodeVolUp):key==RadioKey::VolDown?uint16_t(0x1100|kCodeVolDown):kKey1Released;
}
// Signed number of presses when the knob goes from one of its 16 steps to
// another, so a full turn covers the whole scale of the radio. The radio does
// not report its volume; turning fully down, then fully up lines both up.
inline constexpr int radioPresses(int from,int to,int radioSteps,int knobSteps=16) {
  return (to*radioSteps+knobSteps/2)/knobSteps-(from*radioSteps+knobSteps/2)/knobSteps;
}
