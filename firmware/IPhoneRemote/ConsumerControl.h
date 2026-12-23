#pragma once
#include <cstdint>
#include <cstring>
inline uint16_t consumerUsage(const char *command) {
  if (!command) return 0;
  struct Entry { const char *name; uint16_t usage; };
  static const Entry entries[] = {{"toggle",0xCD},{"play",0xB0},{"pause",0xB1},
    {"stop",0xB7},{"next",0xB5},{"prev",0xB6},{"volup",0xE9},{"voldown",0xEA},{"mute",0xE2}};
  for (const auto &entry : entries) {
    if (std::strcmp(command, entry.name) == 0) return entry.usage;
  }
  return 0;
}
