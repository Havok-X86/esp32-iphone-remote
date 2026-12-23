#pragma once
#include <Arduino.h>
#include "LampEffects.h"
#include "PanelConfig.h"
// PWM output shared by normal and update mode. digitalWrite() has no effect on attached pins.
inline bool lampsAttach(const PanelPinConfig &pins) {
  bool ok=true;
  for (auto pin:pins.ledPins) ok=ledcAttach(uint8_t(pin),5000,10) && ok;
  return ok;
}
inline void lampWrite(const PanelPinConfig &pins,size_t index,uint8_t level) {
  const uint32_t duty=lampDuty(level);
  ledcWrite(uint8_t(pins.ledPins[index]),pins.ledsActiveHigh?duty:kLampDutyMax-duty);
}
