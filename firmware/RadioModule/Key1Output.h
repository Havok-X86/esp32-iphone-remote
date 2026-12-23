#pragma once
#include "PanelLink.h"
// Placeholder: touches no GPIO until the KEY1 idle voltage is measured (3.3 V at
// most) and this sketch is ported to the XIAO nRF52840. Frames: Key1Volume.h.
// The real driver must keep KEY1 disconnected at boot, reset and release.
class Key1Output {
public:
  bool begin() { return false; }
  bool ready() const { return false; }
  const char *error() const { return "key1_voltage_not_measured"; }
  void set(RadioKey) {}  // RadioKey::None = disconnected from KEY1
};
