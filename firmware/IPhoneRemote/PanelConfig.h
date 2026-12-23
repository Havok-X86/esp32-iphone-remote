#pragma once
#include <array>
#include <cstddef>
struct PanelPinConfig {
  bool enabled=false;
  bool pinMapConfirmed=false;
  std::array<int,3> switchPins{{-1,-1,-1}};
  std::array<int,3> ledPins{{-1,-1,-1}};
  int potPin=-1;
  bool switchesActiveLow=true;
  bool ledsActiveHigh=true;
};
// Seeed Studio XIAO ESP32-C6: D1=GPIO1, D2=GPIO2, D3=GPIO21;
// D4=GPIO22, D5=GPIO23, D8=GPIO19 (third LED), D0/A0=GPIO0. White 5 mm LEDs via 33 ohm directly on D4/D5, 3V3 only.
inline constexpr PanelPinConfig kPanelPins{
  true, true, {{1,2,21}}, {{22,23,19}}, 0, true, true
};
inline bool pinMapCompleteAndUnique(const PanelPinConfig &c) {
  const std::array<int,7> all{{c.switchPins[0],c.switchPins[1],c.switchPins[2],c.ledPins[0],c.ledPins[1],c.ledPins[2],c.potPin}};
  for (size_t i=0;i<all.size();++i) {
    if (all[i]<0) return false;
    for (size_t j=0;j<i;++j) if (all[i]==all[j]) return false;
  }
  return true;
}
