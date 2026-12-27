#pragma once
#include <cstdint>
// Radio volume as resistance on KEY2, made by an MCP42100 (2 x 100 kOhm).
// KEY2 -> PA0, PW0 + PB0 -> GND. Shutdown opens PA0 = no button pressed.
// Pure logic, tested on the host. SPI mode 0, 16 bits per frame, MSB first.
inline constexpr uint16_t kKey2Released=0x2100;     // shut down potentiometer 0
inline constexpr uint16_t kPotsReleased=0x2300;     // both, send first after power-on
inline constexpr uint8_t kCodeMax=244;  // about 4.9 kOhm, the least that keeps KEY2 below 1 mA
inline constexpr uint32_t kPotOhms=100000,kWiperOhms=175;  // nominal, +-30 %

inline constexpr uint32_t key2Ohms(uint8_t code) { return kPotOhms*(256u-code)/256u+kWiperOhms; }
// Any resistance the keypad asks for. -1: outside the range, or below the 1 mA limit.
inline constexpr int key2Code(uint32_t ohms) {
  if (ohms<key2Ohms(kCodeMax) || ohms>key2Ohms(0)) return -1;
  return 256-int(((ohms-kWiperOhms)*256u+kPotOhms/2)/kPotOhms);
}
// Anything but an allowed code leaves KEY2 open.
inline constexpr uint16_t key2Frame(int code) { return code>=0 && code<=kCodeMax?uint16_t(0x1100|code):kKey2Released; }
