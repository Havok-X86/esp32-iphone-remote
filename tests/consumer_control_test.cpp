#include <cassert>
#include <cstdio>
#include "../firmware/IPhoneRemote/ConsumerControl.h"
int main() {
  assert(consumerUsage("toggle") == 0x00CD);
  struct Case { const char *command; uint16_t usage; };
  const Case cases[] = {{"play",0xB0},{"pause",0xB1},{"stop",0xB7},
    {"next",0xB5},{"prev",0xB6},{"volup",0xE9},{"voldown",0xEA},{"mute",0xE2}};
  for (const auto &c : cases) assert(consumerUsage(c.command) == c.usage);
  assert(consumerUsage("invalid") == 0);
  assert(consumerUsage("") == 0);
  assert(consumerUsage(nullptr) == 0);
  std::puts("PASS: all supported commands map correctly; invalid commands rejected");
}
