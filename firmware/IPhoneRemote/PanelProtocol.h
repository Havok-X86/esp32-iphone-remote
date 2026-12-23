#pragma once
#include <cstdint>
#include <cstring>
enum class PanelCommandKind { NotPanel, Status, Sim, SimOff, Led, Call, Knob, Error };
struct PanelCommand { PanelCommandKind kind=PanelCommandKind::NotPanel;uint16_t first=0,second=0; };
inline bool panelUnsigned(const char *&cursor,uint16_t max,uint16_t &out) {
  while (*cursor==' ') ++cursor;
  if (*cursor<'0'||*cursor>'9') return false;
  uint32_t value=0;
  while (*cursor>='0'&&*cursor<='9') {
    value=value*10+uint32_t(*cursor-'0');
    if (value>max) return false;
    ++cursor;
  }
  if (*cursor && *cursor!=' ') return false;
  out=uint16_t(value);return true;
}
inline PanelCommand parsePanelCommand(const char *line) {
  if (!line) return {};
  if (std::strcmp(line,"panel")==0) return {PanelCommandKind::Status,0,0};
  if (std::strcmp(line,"panel_sim_off")==0) return {PanelCommandKind::SimOff,0,0};
  const bool sim=std::strncmp(line,"panel_sim ",10)==0;
  const bool led=std::strncmp(line,"panel_led ",10)==0;
  if (sim||led) {
    const char *cursor=line+10;
    uint16_t first=0,second=0;
    if (!panelUnsigned(cursor,sim?7:3,first) || !panelUnsigned(cursor,sim?4095:1,second)) return {PanelCommandKind::Error,0,0};
    while (*cursor==' ') ++cursor;
    if (*cursor || (led&&first==0)) return {PanelCommandKind::Error,0,0};
    return {sim?PanelCommandKind::Sim:PanelCommandKind::Led,first,second};
  }
  const bool call=std::strncmp(line,"panel_call ",11)==0;
  const bool knob=std::strncmp(line,"panel_knob ",11)==0;
  if (call||knob) {
    const char *cursor=line+11;uint16_t value=0;
    if (!panelUnsigned(cursor,1,value)) return {PanelCommandKind::Error,0,0};
    while (*cursor==' ') ++cursor;
    if (*cursor) return {PanelCommandKind::Error,0,0};
    return {call?PanelCommandKind::Call:PanelCommandKind::Knob,value,0};
  }
  if (std::strncmp(line,"panel_",6)==0) return {PanelCommandKind::Error,0,0};
  return {};
}
