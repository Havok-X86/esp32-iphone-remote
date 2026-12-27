#include <Arduino.h>
#include <initializer_list>
#include <Adafruit_TinyUSB.h>
#include <bluefruit.h>
#include <InternalFileSystem.h>
#include "PanelLink.h"
#include "Key2Output.h"
#include "OutputHold.h"
#include "Storage.h"
#include "UpdateReceiver.h"

// Module behind the radio (XIAO nRF52840): the keypad connects over BLE and this
// board shows on KEY2 the resistance the keypad asks for. See docs/radio-module.md.
static const char *kVersion="1.1.0";
static const char *kName="C6-Radio-Module";
BLEService linkService(LINK_SERVICE);
BLECharacteristic sessionChar(LINK_SESSION),commandChar(LINK_COMMAND),stateChar(LINK_STATE);
Key2Output key2;
OutputHold output;
UpdateReceiver updates;
LinkReceiver receiver;
LinkSession session;
uint8_t linkKey[kLinkKeySize];
bool haveKey=false,bleReady=false;
struct Incoming { uint16_t conn;uint8_t length;uint8_t data[sizeof(LinkCommand)]; };
QueueHandle_t incoming;
volatile uint16_t keypad=BLE_CONN_HANDLE_INVALID;  // link whose last command had a valid tag
struct Link { volatile bool used;volatile uint32_t since; } links[2];
volatile uint32_t droppedLinks=0;
uint32_t pressCount=0,commandCount=0,rejected=0;
char line[64];size_t lineLength=0;bool discardLine=false;

void led(uint8_t pin,bool on) { digitalWrite(pin,on?LOW:HIGH); }
void error(const char *text) { Serial.printf("{\"type\":\"error\",\"error\":\"%s\"}\n",text); }
void status() {
  uint8_t mac[6];const uint8_t type=Bluefruit.getAddr(mac);
  Serial.printf("{\"type\":\"status\",\"device\":\"radio_module\",\"firmware\":\"%s\",\"slot\":\"%c\",\"pending\":%s,\"address\":\"%02X:%02X:%02X:%02X:%02X:%02X\",\"address_type\":%u,\"ble\":%s,\"key\":%s,\"keypad\":%s,\"links\":%u,",
    kVersion,'a'+int(Storage::runningSlot()),Storage::pending()?"true":"false",mac[5],mac[4],mac[3],mac[2],mac[1],mac[0],type,
    bleReady?"true":"false",haveKey?"true":"false",keypad!=BLE_CONN_HANDLE_INVALID?"true":"false",unsigned(Bluefruit.connected()));
  Serial.printf("\"commands\":%lu,\"rejected\":%lu,\"presses\":%lu,\"ohms\":%lu,\"reset_reason\":%lu,\"uptime_ms\":%lu}\n",
    (unsigned long)commandCount,(unsigned long)rejected,(unsigned long)pressCount,(unsigned long)(output.code()<0?0:key2Ohms(uint8_t(output.code()))),(unsigned long)readResetReason(),(unsigned long)millis());
}
void sendState(uint32_t sequence) {
  LinkState s{};
  s.pressed=output.key();s.updating=updates.active();s.sequence=sequence;
  linkSign(s,'S',linkKey,session.nonce);
  stateChar.notify(keypad,&s,sizeof(s));
}
void execute(const Incoming &in) {
  LinkCommand c;
  if (!haveKey || !linkOpen(in.data,in.length,'C',linkKey,session.nonce,c)) { ++rejected;Bluefruit.disconnect(in.conn);return; }
  if (keypad!=in.conn) { keypad=in.conn;Serial.println("{\"type\":\"keypad\",\"linked\":true}"); }
  if (receiver.fresh(c.sequence)) {
    session.lastSequence=receiver.last();sessionChar.write(&session,sizeof(session));
    if (c.op!=LinkOp::Ping) ++commandCount;
    if (c.op==LinkOp::Output && !updates.active()) {
      const LinkOutput o=LinkOutput::unpack(c.output);
      if (!output.remote(o.ohms,o.key,millis())) error("invalid_ohms");
    }
  }
  sendState(c.sequence);
}
void onCommand(uint16_t conn,BLECharacteristic*,uint8_t *data,uint16_t length) {
  Incoming in{conn,uint8_t(length),{}};
  if (length>sizeof(in.data)) return;
  memcpy(in.data,data,length);xQueueSend(incoming,&in,0);
}
void onConnect(uint16_t conn) { if (conn<2) { links[conn].since=millis();links[conn].used=true; } }
void onDisconnect(uint16_t conn,uint8_t) {
  if (conn<2) { links[conn].used=false;droppedLinks=droppedLinks|(1u<<conn); }
}
void serviceLinks() {
  const uint32_t dropped=droppedLinks;
  if (dropped) {
    taskENTER_CRITICAL();droppedLinks=droppedLinks&~dropped;taskEXIT_CRITICAL();
    for (uint16_t c=0;c<2;++c) if (dropped&(1u<<c)) {
      updates.disconnected(c);
      if (keypad==c) { keypad=BLE_CONN_HANDLE_INVALID;if (!output.testing()) output.stop();Serial.println("{\"type\":\"keypad\",\"linked\":false}"); }
    }
  }
  // A stranger or a crashed program must not occupy a link for long.
  for (uint16_t c=0;c<2;++c) {
    if (!links[c].used) continue;
    if (c==keypad || c==updates.peer()) links[c].since=millis();
    else if (uint32_t(millis()-links[c].since)>=20000) { links[c].since=millis();Bluefruit.disconnect(c); }
  }
  static uint32_t lastCheck=0;
  if (uint32_t(millis()-lastCheck)>=1000) {
    lastCheck=millis();
    if (bleReady && Bluefruit.connected()<2 && !Bluefruit.Advertising.isRunning()) Bluefruit.Advertising.start(0);
  }
}
bool startBle() {
  Bluefruit.autoConnLed(false);
  Bluefruit.configPrphConn(247,24,3,1);
  if (!Bluefruit.begin(2,0)) return false;
  Bluefruit.setName(kName);Bluefruit.setTxPower(4);
  Bluefruit.Periph.setConnectCallback(onConnect);Bluefruit.Periph.setDisconnectCallback(onDisconnect);
  if (InternalFS.exists("/prefs")) InternalFS.format();  // left by the previous program (Meshtastic)
  if (!updates.begin(kVersion) || linkService.begin()!=ERROR_NONE) return false;
  sessionChar.setProperties(CHR_PROPS_READ);sessionChar.setPermission(SECMODE_OPEN,SECMODE_NO_ACCESS);sessionChar.setFixedLen(sizeof(session));
  commandChar.setProperties(CHR_PROPS_WRITE);commandChar.setPermission(SECMODE_NO_ACCESS,SECMODE_OPEN);commandChar.setMaxLen(sizeof(LinkCommand));
  commandChar.setWriteCallback(onCommand,false);
  stateChar.setProperties(CHR_PROPS_NOTIFY);stateChar.setPermission(SECMODE_OPEN,SECMODE_NO_ACCESS);stateChar.setFixedLen(sizeof(LinkState));
  if (sessionChar.begin()!=ERROR_NONE || commandChar.begin()!=ERROR_NONE || stateChar.begin()!=ERROR_NONE) return false;
  uint8_t available=0;
  while (available<sizeof(session.nonce)) { sd_rand_application_bytes_available_get(&available);delay(1); }
  if (sd_rand_application_vector_get(session.nonce,sizeof(session.nonce))!=NRF_SUCCESS) return false;
  session.lastSequence=0;sessionChar.write(&session,sizeof(session));
  haveKey=Storage::loadKey(linkKey);
  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addService(linkService);
  Bluefruit.ScanResponse.addName();
  Bluefruit.Advertising.restartOnDisconnect(true);
  Bluefruit.Advertising.setInterval(64,160);  // 40 ms, later 100 ms
  Bluefruit.Advertising.setFastTimeout(30);
  return Bluefruit.Advertising.start(0);
}
void command(const char *text) {
  if (!strcmp(text,"status")) { status();return; }
  if (!strcmp(text,"stop")) { output.stop();status();return; }
  if (!strncmp(text,"ohms ",5)) {  // USB only: for a meter between PA0 and GND
    if (!output.test(strtoul(text+5,nullptr,10),millis())) { error("invalid_ohms");return; }
    Serial.printf("{\"type\":\"test\",\"ohms\":%lu,\"code\":%d}\n",(unsigned long)key2Ohms(uint8_t(output.code())),output.code());return;
  }
  if (!strncmp(text,"key ",4)) {  // USB only
    uint8_t key[kLinkKeySize];
    if (!parseLinkKey(text+4,key)) { error("invalid_key");return; }
    if (!Storage::saveKey(key)) { error("key_save_failed");return; }
    memcpy(linkKey,key,sizeof(key));haveKey=true;
    if (keypad!=BLE_CONN_HANDLE_INVALID) Bluefruit.disconnect(keypad);
    Serial.println("{\"type\":\"key\",\"saved\":true}");return;
  }
  if (!strcmp(text,"help")) { Serial.println("{\"type\":\"help\",\"commands\":[\"status\",\"stop\",\"ohms N\",\"key HEX\"]}");return; }
  error("unknown_command");
}
// A stuck program is restarted, so KEY2 cannot stay pressed.
void startWatchdog() {
  NRF_WDT->CONFIG=1;NRF_WDT->CRV=8*32768;NRF_WDT->RREN=1;NRF_WDT->TASKS_START=1;
}
void setup() {
  key2.begin();
  for (uint8_t pin:{uint8_t(LED_RED),uint8_t(LED_GREEN),uint8_t(LED_BLUE)}) { pinMode(pin,OUTPUT);led(pin,false); }
  startWatchdog();
#ifdef MODULE_TEST_HANG  // tests/module_update_hardware.py: the loader must return to the old program
  for (;;) {}
#endif
  Serial.begin(115200);
  incoming=xQueueCreate(8,sizeof(Incoming));
  bleReady=incoming && startBle();
}
void loop() {
  if (bleReady || millis()<20000) NRF_WDT->RR[0]=WDT_RR_RR_Reload;  // no BLE: restart, or go back to the old program
  Incoming in;
  while (incoming && xQueueReceive(incoming,&in,0)==pdTRUE) execute(in);
  serviceLinks();
  while (Serial.available()) {
    const char c=char(Serial.read());
    if (c=='\r') continue;
    if (c=='\n') {
      if (discardLine) error("line_too_long");
      else if (lineLength) { line[lineLength]='\0';command(line); }
      lineLength=0;discardLine=false;
    } else if (!discardLine) {
      if (lineLength<sizeof(line)-1 && c>=32 && c<=126) line[lineLength++]=c;
      else discardLine=true;
    }
  }
  const uint32_t now=millis();
  output.tick(now);
  if (key2.set(output.code())) {
    const bool on=key2.shown()>=0;if (on) ++pressCount;
    Serial.printf("{\"type\":\"key2\",\"key\":\"%s\",\"ohms\":%lu}\n",radioKeyName(output.key()),(unsigned long)(on?key2Ohms(uint8_t(key2.shown())):0));  // 0 = open
  }
  led(LED_GREEN,output.key()==RadioKey::VolUp);led(LED_RED,output.key()==RadioKey::VolDown);
  static uint32_t lastRefresh=0;
  if (uint32_t(now-lastRefresh)>=1000) { lastRefresh=now;key2.refresh();led(LED_BLUE,keypad!=BLE_CONN_HANDLE_INVALID); }
  static bool checked=false;
  if (!checked && bleReady && now>=10000) { checked=true;if (Storage::pending() && Storage::confirm()) Serial.println("{\"type\":\"update_confirmed\"}"); }
  // Checking a signature takes a moment: first open KEY2.
  if (updates.requested() || updates.active()) { output.stop(); }
  if (key2.shown()<0) updates.tick();
  delay(1);
}
