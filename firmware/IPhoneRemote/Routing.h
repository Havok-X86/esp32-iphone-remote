#pragma once
#include <cstddef>
#include <cstdint>
#include "ConsumerControl.h"
enum class Target { None, Phone, Radio };
inline Target targetForCommand(const char *command) {
  const uint16_t usage = consumerUsage(command);
  if (!usage) return Target::None;
  return Target::Phone;
}
inline const char *targetName(Target role) {
  return role == Target::Phone ? "phone" : role == Target::Radio ? "radio" : "unassigned";
}
struct RoutedPeer { Target role; uint16_t handle; };
inline int selectPeerIndex(Target role, const RoutedPeer *peers, size_t count) {
  if (role == Target::None) return -1;
  int result = -1;
  for (size_t i=0;i<count;++i) {
    if (peers[i].role != role) continue;
    if (result >= 0) return -2;
    result = int(i);
  }
  return result;
}
