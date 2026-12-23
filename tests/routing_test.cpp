#include <cassert>
#include <cstdio>
#include "../firmware/IPhoneRemote/Routing.h"
int main() {
  const char *commands[] = {"pause","volup","voldown","mute","toggle","play","stop","next","prev"};
  for (const auto command : commands) assert(targetForCommand(command) == Target::Phone);
  assert(targetForCommand("invalid") == Target::None);
  assert(targetForCommand(nullptr) == Target::None);
  const RoutedPeer both[] = {{Target::Phone,5},{Target::Radio,9}};
  assert(selectPeerIndex(targetForCommand("next"),both,2) == 0);
  assert(selectPeerIndex(targetForCommand("volup"),both,2) == 0);
  assert(selectPeerIndex(targetForCommand("mute"),both,2) == 0);
  const RoutedPeer onlyPhone[] = {{Target::Phone,5}};
  assert(selectPeerIndex(targetForCommand("volup"),onlyPhone,1) == 0);
  const RoutedPeer onlyRadio[] = {{Target::Radio,9}};
  assert(selectPeerIndex(targetForCommand("volup"),onlyRadio,1) == -1);
  assert(selectPeerIndex(Target::Phone,nullptr,0) == -1);
  const RoutedPeer ambiguous[] = {{Target::Phone,5},{Target::Phone,9}};
  assert(selectPeerIndex(Target::Phone,ambiguous,2) == -2);
  const RoutedPeer unknown[] = {{Target::None,5}};
  assert(selectPeerIndex(Target::Phone,unknown,1) == -1);
  std::puts("PASS: playback, volume and mute target phone only; missing or ambiguous phone rejected");
}
