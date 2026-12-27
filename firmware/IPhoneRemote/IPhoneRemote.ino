#include <Arduino.h>
#include <BLE.h>
#include <Preferences.h>
#include <atomic>
#include <vector>
#include "ConsumerControl.h"
#include "Routing.h"
#include "UsbConsole.h"
#include "PanelController.h"
#include "UpdateMode.h"
#include "PhoneReset.h"
#include "AppleMedia.h"
#include "AppleCalls.h"
#include "ModuleLink.h"
#include "VolumeRoute.h"

UsbConsole console;
PanelController panel;
Preferences preferences;
static const char *kName = "C6-iPhone-Pilot";
static const char *kVersion = "1.18.0";
static const size_t kMaxPeers = 2;
static const uint8_t kReportMap[] = {
  0x05,0x0C,0x09,0x01,0xA1,0x01,0x85,0x01,
  0x15,0x00,0x26,0xFF,0x03,0x19,0x00,0x2A,0xFF,0x03,
  0x75,0x10,0x95,0x01,0x81,0x00,0xC0
};
BLEServer server;
BLECharacteristic inputReport;
std::atomic<bool> refreshAdvertising{false};
String phoneIdentity;
String radioIdentity;
uint32_t sentCount = 0;
extern bool knobSyncRequested;
uint32_t lastSentMs = 0;
char lineBuffer[96];
size_t lineLength = 0;
bool discardLine = false;
UpdateMode updateMode(console,kVersion);
AppleMedia media;
AppleCalls calls;
ModuleLink moduleLink;
VolumeRoute volumeRoute;

// A new image is confirmed in loop() only after BLE has run for 10 s.
// Until then a crash or reset returns to the previous firmware.
extern "C" bool verifyRollbackLater() { return true; }
void confirmHealthyImage() {
  static bool done=false;
  if (done || millis()<10000) return;
  done=true;
  if (UpdateMode::imagePending() && esp_ota_mark_app_valid_cancel_rollback()==ESP_OK)
    console.println("{\"type\":\"update_confirmed\"}");
}
void enterUpdateMode() {
  if (UpdateMode::imagePending()) { console.println("{\"type\":\"error\",\"error\":\"new_firmware_not_confirmed_yet\"}");return; }
  console.println("{\"type\":\"update_mode\",\"state\":\"restarting\"}");
  delay(100);
  UpdateMode::reboot();
}

String identityOf(const BLEConnInfo &peer) { return peer.getIdAddress().toString(); }
Target roleOf(const BLEConnInfo &peer) {
  const String id = identityOf(peer);
  if (phoneIdentity.length() && id == phoneIdentity) return Target::Phone;
  if (radioIdentity.length() && id == radioIdentity) return Target::Radio;
  return Target::None;
}

void printPeers() {
  String out = "{\"type\":\"peers\",\"devices\":[";
  const auto peers = server.getConnections();
  for (size_t i=0;i<peers.size();++i) {
    const auto &peer = peers[i];
    if (i) out += ',';
    out += "{\"identity\":\"" + identityOf(peer) + "\",\"address\":\"" + peer.getAddress().toString();
    out += "\",\"role\":\"" + String(targetName(roleOf(peer))) + "\",\"handle\":" + String(peer.getHandle());
    out += ",\"encrypted\":" + String(peer.isEncrypted()?"true":"false");
    out += ",\"subscribed\":" + String(inputReport.isSubscribed(peer.getHandle())?"true":"false") + '}';
  }
  out += "]}";
  console.println(out.c_str());
}

void status() {
  const auto peers = server.getConnections();
  bool encrypted = false;
  for (const auto &peer : peers) encrypted |= peer.isEncrypted();
  console.printf("{\"type\":\"ble_info\",\"address\":\"%s\",\"advertising\":%s,\"name\":\"%s\"}\n",BLE.getAddress().toString().c_str(),BLE.getAdvertising().isAdvertising()?"true":"false",kName);
  console.printf("{\"type\":\"routes\",\"phone\":\"%s\",\"radio\":\"%s\",\"volume_fallback\":false}\n",phoneIdentity.c_str(),radioIdentity.c_str());
  printPeers();
  console.printf("{\"type\":\"status\",\"firmware\":\"%s\",\"slot\":\"%s\",\"pending\":%s,\"name\":\"%s\",\"connected\":%u,\"max_connections\":2,\"subscribers\":%u,\"encrypted\":%s,\"sent\":%lu,\"uptime_ms\":%lu,\"sleep\":false}\n",kVersion,UpdateMode::slot(),UpdateMode::imagePending()?"true":"false",kName,unsigned(peers.size()),unsigned(inputReport.getSubscribedCount()),encrypted?"true":"false",(unsigned long)sentCount,(unsigned long)millis());
}

bool saveRole(Target role,const String &identity) {
  const char *key = role == Target::Phone ? "phone" : "radio";
  if (preferences.putString(key,identity) != identity.length() || preferences.getString(key) != identity) {
    console.println("{\"type\":\"error\",\"error\":\"route_save_failed\"}");return false;
  }
  if (role == Target::Phone) phoneIdentity = identity;
  else radioIdentity = identity;
  console.printf("{\"type\":\"bound\",\"role\":\"%s\",\"identity\":\"%s\",\"persisted\":true}\n",targetName(role),identity.c_str());
  return true;
}
// Controls whichever paired phone is present. If the assigned phone has been
// absent for 5 s and exactly one other paired host uses HID, that host takes over.
void adoptPresentPhone() {
  static uint32_t absentSince=0;
  static bool absent=false;
  int candidate=-1,count=0;
  const auto peers = server.getConnections();
  for (size_t i=0;i<peers.size();++i) {
    const Target role = roleOf(peers[i]);
    if (role == Target::Phone) { absent=false;return; }
    if (role != Target::None || !peers[i].isEncrypted() || peers[i].getIdAddress().isZero() || !inputReport.isSubscribed(peers[i].getHandle())) continue;
    candidate=int(i);++count;
  }
  if (!absent) { absent=true;absentSince=millis(); }
  if (count != 1 || (phoneIdentity.length() && uint32_t(millis()-absentSince)<5000)) return;
  if (saveRole(Target::Phone,identityOf(peers[candidate]))) absent=false;
}
// A known iPhone encrypts the link by itself. Ask only when it has not done so,
// otherwise the redundant request times out after 30 s. A link that stays
// unusable is dropped: that makes the phone reconnect and frees the slot.
static const size_t kLinkSlots = 4;
struct PhoneLinkState { std::atomic<uint32_t> since{0};std::atomic<bool> asked{false}; };
PhoneLinkState links[kLinkSlots];
void superviseLinks() {
  for (const auto &peer : server.getConnections()) {
    PhoneLinkState &link = links[peer.getHandle()%kLinkSlots];
    const uint32_t age = millis()-link.since;
    if (!peer.isEncrypted()) {
      if (age>=2000 && !link.asked.exchange(true)) BLE.getSecurity().startSecurity(peer);
      if (age<45000) continue;  // leaves time to accept pairing on the phone
    } else if (roleOf(peer) != Target::Phone || inputReport.isSubscribed(peer.getHandle()) || age<15000) continue;
    console.println("{\"type\":\"link_reset\",\"reason\":\"not_usable\"}");
    link.since = millis();
    server.disconnect(peer.getHandle());
  }
}
void forgetPhones() {
  for (const auto &peer : server.getConnections()) server.disconnect(peer.getHandle());
  for (int i=0;i<50 && server.getConnectedCount();++i) delay(20);
  auto security = BLE.getSecurity();
  security.deleteAllBonds();
  if (phoneIdentity.length()) preferences.remove("phone");
  if (radioIdentity.length()) preferences.remove("radio");
  const bool ok = security.getBondedDevices().empty() && !preferences.isKey("phone") && !preferences.isKey("radio");
  phoneIdentity = preferences.getString("phone","");
  radioIdentity = preferences.getString("radio","");
  console.printf("{\"type\":\"phones_reset\",\"ok\":%s}\n",ok?"true":"false");
  if (ok) panel.flashAll();
  refreshAdvertising = true;
}

void bindRole(Target role) {
  const auto peers = server.getConnections();
  int selected = -1;
  for (size_t i=0;i<peers.size();++i) {
    if (!peers[i].isEncrypted() || peers[i].getIdAddress().isZero()) continue;
    const Target assigned = roleOf(peers[i]);
    if (assigned != Target::None && assigned != role) continue;
    if (selected >= 0) { console.println("{\"type\":\"error\",\"error\":\"ambiguous_binding\"}");return; }
    selected = int(i);
  }
  if (selected < 0) { console.println("{\"type\":\"error\",\"error\":\"no_eligible_peer\"}");return; }
  saveRole(role,identityOf(peers[selected]));
}

void maintainAdvertising() {
  if (server.getConnectedCount() >= kMaxPeers) {
    if (BLE.getAdvertising().isAdvertising()) BLE.stopAdvertising();
  } else if (!BLE.getAdvertising().isAdvertising()) {
    const auto result = BLE.startAdvertising();
    console.printf("{\"type\":\"advertising\",\"ok\":%s,\"available_slots\":%u}\n",result?"true":"false",unsigned(kMaxPeers-server.getConnectedCount()));
  }
}

void command(const char *name) {
  if (panel.handle(name,console)) return;
  if (moduleLink.handle(name,preferences,console)) return;
  if (strcmp(name,"live") == 0) { panel.askLive(console);return; }
  if (strcmp(name,"status") == 0) { status();return; }
  if (strcmp(name,"peers") == 0) { printPeers();return; }
  if (strcmp(name,"knobsync") == 0) { knobSyncRequested=true;console.println("{\"type\":\"knob_sync\",\"state\":\"requested\"}");return; }
  if (strcmp(name,"media") == 0) { media.print(console);return; }
  if (strcmp(name,"calls") == 0) { calls.print(console);return; }
  if (strcmp(name,"like") == 0) {
    if (!media.send(AppleMedia::kLike)) { console.println("{\"type\":\"error\",\"error\":\"like_not_available\"}"); }
    return;
  }
  if (strcmp(name,"update_mode") == 0) { enterUpdateMode();return; }
  if (strcmp(name,"bindphone") == 0) { bindRole(Target::Phone);return; }
  if (strcmp(name,"bindradio") == 0) { bindRole(Target::Radio);return; }
  if (strcmp(name,"help") == 0) {
    console.println("{\"type\":\"help\",\"commands\":[\"status\",\"peers\",\"bindphone\",\"bindradio\",\"panel\",\"panel_sim\",\"panel_sim_off\",\"panel_led\",\"panel_call\",\"panel_knob\",\"knobsync\",\"update_mode\",\"media\",\"calls\",\"module\",\"module_pair\",\"module_forget\",\"module_steps\",\"module_hold\",\"module_ohms\",\"module_times\",\"module_call\",\"module_keys\",\"module_wait\",\"module_sync\",\"module_test\",\"module_defaults\",\"module_stop\",\"live\",\"like\",\"toggle\",\"play\",\"pause\",\"stop\",\"next\",\"prev\",\"volup\",\"voldown\",\"mute\"],\"routing\":\"media=phone;volume=radio_module_or_phone;mute=phone\"}");return;
  }
  const uint16_t usage = consumerUsage(name);
  const Target target = targetForCommand(name);
  if (!usage || target == Target::None) { console.println("{\"type\":\"error\",\"error\":\"unknown_command\"}");return; }
  const String configured = target == Target::Phone ? phoneIdentity : radioIdentity;
  if (!configured.length()) {
    console.printf("{\"type\":\"error\",\"error\":\"target_not_configured\",\"target\":\"%s\"}\n",targetName(target));return;
  }
  const auto peers = server.getConnections();
  std::vector<RoutedPeer> routes;
  for (const auto &peer : peers) routes.push_back({roleOf(peer),peer.getHandle()});
  const int selected = selectPeerIndex(target,routes.data(),routes.size());
  if (selected < 0) {
    console.printf("{\"type\":\"error\",\"error\":\"%s\",\"target\":\"%s\"}\n",selected == -2?"ambiguous_target":"target_not_connected",targetName(target));return;
  }
  const auto &peer = peers[selected];
  if (!peer.isEncrypted()) { console.println("{\"type\":\"error\",\"error\":\"pairing_required\"}");return; }
  if (!inputReport.isSubscribed(peer.getHandle())) { console.println("{\"type\":\"error\",\"error\":\"hid_not_subscribed\"}");return; }
  if (sentCount && uint32_t(millis()-lastSentMs)<120) { console.println("{\"type\":\"error\",\"error\":\"rate_limited\"}");return; }
  uint8_t report[2] = {uint8_t(usage&0xFF),uint8_t(usage>>8)};
  // Targeted notifications only. The shared readable value remains released.
  const BTStatus pressed = inputReport.notify(peer.getHandle(),report,sizeof(report));
  panel.wait(60);
  report[0] = report[1] = 0;
  const BTStatus released = inputReport.notify(peer.getHandle(),report,sizeof(report));
  lastSentMs = millis();
  if (!pressed || !released) {
    console.printf("{\"type\":\"error\",\"error\":\"notification_failed\",\"press\":\"%s\",\"release\":\"%s\"}\n",pressed.toString(),released.toString());return;
  }
  ++sentCount;
  console.printf("{\"type\":\"sent\",\"command\":\"%s\",\"target\":\"%s\",\"identity\":\"%s\",\"usage\":%u,\"count\":%lu,\"note\":\"Notification queued; effect requires observation\"}\n",name,targetName(target),identityOf(peer).c_str(),usage,(unsigned long)sentCount);
}

int readyPhoneHandle() {
  if (phoneIdentity.length()) for (const auto &peer:server.getConnections())
    if (roleOf(peer)==Target::Phone && peer.isEncrypted() && inputReport.isSubscribed(peer.getHandle())) return peer.getHandle();
  return -1;
}
// B100K -> radio volume while the radio module answers, otherwise iPhone volume.
// iPhone rule: the knob position is the truth. When the phone becomes ready
// without a module, the module is lost (VolumeRoute), or "knobsync" is
// requested, the iPhone volume is driven to the knob level (read live, so
// turning during sync is followed; see PhoneVolumeSync). After sync,
// normal relative steps continue. Steps are never queued while disconnected.
bool knobSyncRequested=false;
void serviceVolumeKnob() {
  static uint32_t lastStep=0;
  static bool phoneWasReady=false;
  static PhoneVolumeSync sync;
  if (!panel.knobEnabled()) return;
  const bool ready=readyPhoneHandle()>=0,wasModule=volumeRoute.toModule();
  volumeRoute.update(moduleLink.ready());
  moduleLink.follow(panel.knobReady()?panel.knobLevel():-1);
  panel.setKnobToRadio(volumeRoute.toModule());
  if (wasModule!=volumeRoute.toModule()) {
    panel.dropVolumeSteps();
    console.printf("{\"type\":\"knob_target\",\"target\":\"%s\"}\n",volumeRoute.toModule()?"radio":"phone");
  }
  const bool syncNow=volumeRoute.phoneSync(ready,ready && !phoneWasReady,moduleLink.paired(),millis());
  if (ready && (syncNow || knobSyncRequested) && panel.knobReady()) {
    sync.start(media.volumeLevel());knobSyncRequested=false;lastStep=millis();
    console.printf("{\"type\":\"knob_sync\",\"state\":\"start\",\"target_level\":%d}\n",panel.knobLevel());
  }
  phoneWasReady=ready;
  if (!ready) { sync.cancel();panel.dropVolumeSteps();return; }
  if (!sync.active() && volumeRoute.toModule()) { panel.dropVolumeSteps();return; }  // a started sync still ends at the knob level
  if (uint32_t(millis()-lastStep)<150 || uint32_t(millis()-lastSentMs)<150) return;
  if (sync.active()) {
    panel.dropVolumeSteps();
    if (const int step=sync.step(panel.knobLevel())) {
      const uint32_t before=sentCount;
      lastStep=millis();command(step>0?"volup":"voldown");
      if (sentCount!=before) sync.sent(step);
      return;
    }
    if (uint32_t(millis()-lastStep)<1000) return;  // the iPhone reports its volume a moment later
    if (sync.finish(media.volumeLevel(),panel.knobLevel())) console.printf("{\"type\":\"knob_sync\",\"state\":\"done\",\"level\":%d}\n",sync.level());
    return;
  }
  if (uint32_t(millis()-lastStep)<250) return;
  const int step=panel.takeVolumeStep();
  if (!step) return;
  lastStep=millis();
  command(step>0?"volup":"voldown");
}

// Physical keys left to right: 1=previous (SW3/D3, LED1), 2=pause (SW2/D2, LED2), 3=next (SW1/D1, LED3).
PhoneReset phoneReset;
void servicePanelSwitches() {
  static const char *kSwitchCommands[3]={"next","toggle","prev"};
  panel.confirmSwitch(panel.takePressedSwitch());  // every press while connected
  // Keys 1, 2, 3 are SW3, SW2, SW1. A long press goes to the module (KeyHold.h),
  // except key 1 while it can still reset the phones (PhoneReset.h).
  uint8_t toModule=0;
  for (int sw=1;sw<=3;++sw) if (moduleLink.takesKey(4-sw) && (sw!=3 || phoneReset.done())) toModule|=uint8_t(1u<<(sw-1));
  panel.setHoldToModule(toModule);
  const int sw=panel.takeClick();
  if (!sw) return;
  if (uint32_t(millis()-lastSentMs)<220) panel.wait(220-uint32_t(millis()-lastSentMs));
  console.printf("{\"type\":\"panel_action\",\"switch\":%d,\"command\":\"%s\"}\n",sw,kSwitchCommands[sw-1]);
  command(kSwitchCommands[sw-1]);
}

void setup() {
  console.begin(115200);
  panel.begin();
  delay(300);
  if (UpdateMode::takeRequest()) updateMode.run();
  if (!preferences.begin("audio_routes",false)) {
    UpdateMode::rollbackIfPending();
    while (true) { console.println("{\"type\":\"fatal\",\"error\":\"preferences_failed\"}");delay(2000); }
  }
  phoneIdentity = preferences.getString("phone","");
  radioIdentity = preferences.getString("radio","");
  const auto initialized = BLE.begin(kName);
  if (!initialized) {
    UpdateMode::rollbackIfPending();
    while (true) { console.printf("{\"type\":\"fatal\",\"error\":\"ble_init_failed\",\"detail\":\"%s\"}\n",initialized.toString());delay(2000); }
  }
  const auto addressSet = BLE.setOwnAddress(BTAddress("C6:BD:A3:8E:96:5E"));
  const auto addressTypeSet = BLE.setOwnAddressType(BTAddress::Type::Random);
  if (!addressSet || !addressTypeSet) {
    UpdateMode::rollbackIfPending();
    while (true) { console.println("{\"type\":\"fatal\",\"error\":\"identity_failed\"}");delay(2000); }
  }
  auto security = BLE.getSecurity();
  security.setIOCapability(BLEIOCapability::NoInputNoOutput);
  security.setAuthenticationMode(true,false,true);
  security.onAuthenticationComplete([](const BLEConnInfo &peer,bool success) {
    console.printf("{\"type\":\"auth\",\"success\":%s,\"identity\":\"%s\"}\n",success?"true":"false",peer.getIdAddress().toString().c_str());
  });
  if (!media.begin()) console.println("{\"type\":\"error\",\"error\":\"media_init_failed\"}");
  if (!calls.begin()) console.println("{\"type\":\"error\",\"error\":\"calls_init_failed\"}");
  if (!moduleLink.begin(preferences)) console.println("{\"type\":\"error\",\"error\":\"module_init_failed\"}");
  server = BLE.createServer();
  server.onConnect([](BLEServer &host,const BLEConnInfo &peer) {
    if (host.getConnectedCount()>kMaxPeers) { host.disconnect(peer.getHandle());return; }
    console.println("{\"type\":\"connected\"}");
    links[peer.getHandle()%kLinkSlots].since = millis();
    links[peer.getHandle()%kLinkSlots].asked = false;
    refreshAdvertising = true;
  });
  server.onDisconnect([](BLEServer &,const BLEConnInfo &,uint8_t reason) {
    console.printf("{\"type\":\"disconnected\",\"reason\":%u}\n",reason);
    refreshAdvertising = true;
  });
  BLEHIDDevice hid(server);
  hid.manufacturer("DIY BLE Remote Lab");
  hid.pnp(0x02,0xFFFF,0xC601,0x0100);
  hid.hidInfo(0x00,0x02);
  hid.reportMap(kReportMap,sizeof(kReportMap));
  inputReport = hid.inputReport(1);
  inputReport.setPermissions(BLEPermission::ReadEncrypted);
  uint8_t released[2] = {0,0};
  inputReport.setValue(released,sizeof(released));
  hid.hidControl().setPermissions(BLEPermission::WriteEncrypted);
  hid.protocolMode().setPermissions(BLEPermission::ReadWriteEncrypted);
  hid.setBatteryLevel(100);
  inputReport.onSubscribe([](BLECharacteristic &,const BLEConnInfo &peer,uint16_t value) {
    console.printf("{\"type\":\"subscription\",\"handle\":%u,\"value\":%u}\n",peer.getHandle(),value);
  });
  const auto started = server.start();
  if (!started) {
    UpdateMode::rollbackIfPending();
    while (true) { console.printf("{\"type\":\"fatal\",\"error\":\"server_start_failed\",\"detail\":\"%s\"}\n",started.toString());delay(2000); }
  }
  auto advertising = BLE.getAdvertising();
  advertising.setAppearance(0x03C0);
  advertising.setName(kName);
  advertising.setScanResponse(false);
  const auto advertised = advertising.start();
  console.printf("{\"type\":\"boot\",\"firmware\":\"%s\",\"name\":\"%s\",\"advertising\":%s,\"sleep\":false}\n",kVersion,kName,advertised?"true":"false");
}

void loop() {
  static uint32_t lastMaintenance = 0;
  if (refreshAdvertising.exchange(false) || uint32_t(millis()-lastMaintenance)>=1000) {
    lastMaintenance = millis();maintainAdvertising();superviseLinks();adoptPresentPhone();
  }
  while (console.available()>0) {
    const char c = char(console.read());
    if (c=='\r') continue;
    if (c=='\n') {
      if (discardLine) console.println("{\"type\":\"error\",\"error\":\"line_too_long\"}");
      else if (lineLength) { lineBuffer[lineLength]='\0';command(lineBuffer); }
      lineLength=0;discardLine=false;
    } else if (!discardLine) {
      if (lineLength<sizeof(lineBuffer)-1 && c>=32 && c<=126) lineBuffer[lineLength++]=c;
      else discardLine=true;
    }
  }
  panel.setConnected(server.getConnectedCount()>0);
  const int phone=readyPhoneHandle();
  panel.setPhoneReady(phone>=0);
  panel.tick(millis(),console);
  confirmHealthyImage();
  if (phoneReset.update(panel.firstKeyDown(),millis())) forgetPhones();
  if (panel.takePauseHold()) enterUpdateMode();
  servicePanelSwitches();
  moduleLink.tick(millis(),calls.ringing(),panel.heldSwitch()?4-panel.heldSwitch():0,console);
  serviceVolumeKnob();
  media.tick(readyPhoneHandle(),millis(),console);
  calls.tick(readyPhoneHandle(),media.settled(),millis(),console);
  delay(5);
}
