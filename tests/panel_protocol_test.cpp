#include <cassert>
#include <cstdio>
#include "../firmware/IPhoneRemote/PanelProtocol.h"
#include "../firmware/IPhoneRemote/PanelConfig.h"
int main() {
  assert(parsePanelCommand("panel_call 1").kind==PanelCommandKind::Call);
  assert(parsePanelCommand("panel_knob 0").kind==PanelCommandKind::Knob);
  assert(parsePanelCommand("panel_call 2").kind==PanelCommandKind::Error);
  assert(parsePanelCommand("panel_knob 1 x").kind==PanelCommandKind::Error);
  assert(parsePanelCommand("panel_call").kind==PanelCommandKind::Error);
  assert(parsePanelCommand("panel").kind==PanelCommandKind::Status);
  assert(parsePanelCommand("panel_sim_off").kind==PanelCommandKind::SimOff);
  auto sim=parsePanelCommand("panel_sim 7 4095");
  assert(sim.kind==PanelCommandKind::Sim && sim.first==7 && sim.second==4095);
  auto led=parsePanelCommand("panel_led 2 1");
  assert(led.kind==PanelCommandKind::Led && led.first==2 && led.second==1);
  const char *invalid[]={"panel_sim","panel_sim 8 0","panel_sim 0 4096","panel_sim -1 10",
    "panel_sim 1 2 3","panel_sim 0 99999999999999999999999","panel_led 0 1","panel_led 4 1",
    "panel_led 1 2","panel_led 1 -1","panel_unknown"};
  for (auto s:invalid) assert(parsePanelCommand(s).kind==PanelCommandKind::Error);
  assert(parsePanelCommand("volup").kind==PanelCommandKind::NotPanel);
  assert(parsePanelCommand(nullptr).kind==PanelCommandKind::NotPanel);
  constexpr PanelPinConfig config{};
  static_assert(!config.enabled && !config.pinMapConfirmed,"Physical GPIO must be opt-in");
  assert(!pinMapCompleteAndUnique(config));
  PanelPinConfig assigned;assigned.switchPins={{1,2,3}};assigned.ledPins={{4,5,6}};assigned.potPin=0;
  assert(pinMapCompleteAndUnique(assigned));
  assigned.ledPins[1]=3;assert(!pinMapCompleteAndUnique(assigned));
  assert(kPanelPins.enabled && kPanelPins.pinMapConfirmed);
  assert((kPanelPins.switchPins==std::array<int,3>{{1,2,21}}));
  assert((kPanelPins.ledPins==std::array<int,3>{{22,23,19}}));
  assert(kPanelPins.potPin==0 && pinMapCompleteAndUnique(kPanelPins));
  std::puts("PASS: strict commands, opt-in GPIO and verified XIAO ESP32-C6 pin assignment");
}
