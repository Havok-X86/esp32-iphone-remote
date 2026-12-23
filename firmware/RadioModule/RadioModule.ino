#include <Arduino.h>
#include <Preferences.h>
#include "PanelLink.h"
#include "EspNowLink.h"
#include "UsbConsole.h"
#include "KeyPress.h"
#include "Key1Output.h"

// Module behind the radio: receives keypad commands and emulates KEY1 buttons.
static const char *kVersion="0.1.0";
static constexpr int kLedPin=15;  // XIAO ESP32-C6 user LED, active low
UsbConsole console;
Preferences preferences;
EspNowLink radioLink;
LinkReceiver receiver;
KeyPress keyPress;
Key1Output key1;
String peerMac;
bool dryRun=false;  // RAM only: LED instead of KEY1
RadioKey shown=RadioKey::None;
uint32_t pressCount=0;
char lineBuffer[64];
size_t lineLength=0;
bool discardLine=false;

void error(const char *text) { console.printf("{\"type\":\"error\",\"error\":\"%s\"}\n",text); }
void status() {
  console.printf("{\"type\":\"status\",\"device\":\"radio_module\",\"firmware\":\"%s\",\"mac\":\"%s\",\"peer\":\"%s\",\"link_ready\":%s,\"link_error\":\"%s\",\"key1_ready\":%s,\"key1_error\":\"%s\",\"dry_run\":%s,\"presses\":%lu}\n",
    kVersion,EspNowLink::ownMac().c_str(),peerMac.c_str(),radioLink.ready()?"true":"false",radioLink.error(),
    key1.ready()?"true":"false",key1.error(),dryRun?"true":"false",(unsigned long)pressCount);
}
LinkStatus press(RadioKey key,uint32_t holdMs) {
  if (!dryRun && !key1.ready()) return LinkStatus::OutputDisabled;
  if (!keyPress.start(key,millis(),holdMs)) return LinkStatus::Busy;
  ++pressCount;
  console.printf("{\"type\":\"key1\",\"key\":\"%s\",\"hold_ms\":%lu,\"dry_run\":%s}\n",radioKeyName(key),(unsigned long)holdMs,dryRun?"true":"false");
  return LinkStatus::Accepted;
}
void applyOutput() {
  const RadioKey wanted=keyPress.output();
  if (wanted==shown) return;
  shown=wanted;
  if (key1.ready()) key1.set(dryRun?RadioKey::None:wanted);
  digitalWrite(kLedPin,wanted==RadioKey::None?HIGH:LOW);
}
void command(const char *line) {
  if (!strcmp(line,"status")) { status();return; }
  if (!strcmp(line,"help")) { console.println("{\"type\":\"help\",\"commands\":[\"status\",\"radiopeer MAC\",\"press KEY\",\"hold KEY\",\"dryrun 0|1\"],\"keys\":[\"volup\",\"voldown\",\"mute\"]}");return; }
  if (!strcmp(line,"dryrun 0") || !strcmp(line,"dryrun 1")) {
    if (keyPress.busy()) { error("busy");return; }
    dryRun=line[7]=='1';status();return;
  }
  if (!strncmp(line,"radiopeer ",10)) {
    uint8_t mac[6];
    if (!parseMac(line+10,mac)) { error("invalid_mac");return; }
    if (preferences.putString("peer",line+10)!=17) { error("peer_save_failed");return; }
    peerMac=line+10;
    if (!radioLink.begin(mac)) { error(radioLink.error());return; }
    console.printf("{\"type\":\"radio_peer\",\"peer\":\"%s\",\"persisted\":true}\n",peerMac.c_str());return;
  }
  const bool hold=!strncmp(line,"hold ",5),tap=!strncmp(line,"press ",6);
  if (hold || tap) {
    const RadioKey key=radioKeyFromName(line+(hold?5:6));
    if (key==RadioKey::None) { error("unknown_key");return; }
    const LinkStatus result=press(key,hold?KeyPress::learnMs:KeyPress::pressMs);
    if (result==LinkStatus::Busy) error("busy");
    else if (result==LinkStatus::OutputDisabled) error(key1.error());
    return;
  }
  error("unknown_command");
}
void serviceLink() {
  LinkPacket packet;
  while (radioLink.receive(packet)) {
    if (packet.type!=LinkType::Command) continue;
    LinkStatus result=LinkStatus::Accepted;
    if (!receiver.duplicate(packet)) {
      result=press(packet.key,KeyPress::pressMs);
      if (result==LinkStatus::Accepted) receiver.accepted(packet);
    }
    radioLink.send(LinkReceiver::ack(packet,result));
  }
}
void setup() {
  key1.begin();  // first: KEY1 must be disconnected before anything else runs
  digitalWrite(kLedPin,HIGH);pinMode(kLedPin,OUTPUT);digitalWrite(kLedPin,HIGH);
  console.begin(115200);
  delay(300);
  if (!preferences.begin("radio_module",false)) {
    while (true) { console.println("{\"type\":\"fatal\",\"error\":\"preferences_failed\"}");delay(2000); }
  }
  peerMac=preferences.getString("peer","");
  uint8_t mac[6];
  if (parseMac(peerMac.c_str(),mac)) radioLink.begin(mac);
  status();
}
void loop() {
  while (console.available()>0) {
    const char c=char(console.read());
    if (c=='\r') continue;
    if (c=='\n') {
      if (discardLine) error("line_too_long");
      else if (lineLength) { lineBuffer[lineLength]='\0';command(lineBuffer); }
      lineLength=0;discardLine=false;
    } else if (!discardLine) {
      if (lineLength<sizeof(lineBuffer)-1 && c>=32 && c<=126) lineBuffer[lineLength++]=c;
      else discardLine=true;
    }
  }
  keyPress.tick(millis());
  serviceLink();
  applyOutput();
  delay(2);
}
