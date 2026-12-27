#pragma once
#include <Arduino.h>
#include <atomic>
#include <Preferences.h>
#include <host/ble_hs.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "PanelLink.h"
#include "RadioDrive.h"
#include "UsbConsole.h"
// BLE central towards the radio module. The keypad stays a peripheral for the
// iPhone, so the iPhone sees no change. Connects to one stored address and
// counts the module as present only after an answer signed with the shared key.
class ModuleLink {
  enum class State : uint8_t { Off, Connecting, Setup, Active };
  enum class Kind : uint8_t { Connected, Disconnected, SetupDone, SetupFailed, Reply };
  struct Event { Kind kind;uint8_t length;uint16_t connection;int32_t status;uint8_t data[20]; };
  static inline ModuleLink *self_=nullptr;
  const ble_uuid_any_t service_=uuid(LINK_SERVICE),session_=uuid(LINK_SESSION),command_=uuid(LINK_COMMAND),state_=uuid(LINK_STATE);
  QueueHandle_t queue_=nullptr;
  State phase_=State::Off;  // main loop only
  std::atomic<int> connection_{-1};
  std::atomic<uint16_t> stateHandle_{0};
  uint16_t first_=0,last_=0,sessionHandle_=0,commandHandle_=0,cccd_=0,previous_=0;
  std::atomic<uint8_t> step_{0};  // of the setup: 1 service, 2 descriptors, 3 subscribe, 4 session, 5 done
  uint32_t setupMs_=0;
  uint32_t since_=0,retryAt_=0,connects_=0,replies_=0;
  int32_t lastStatus_=0;
  bool paired_=false,ready_=false;
  ble_addr_t address_{};
  char addressText_[18]="";
  uint8_t key_[kLinkKeySize]={};
  LinkSession remote_{};
  uint8_t lastNonce_[16]={};  // of the module that last answered; new at each of its starts
  LinkSender sender_;
  RadioDrive drive_;
  LinkState shown_{};
  int radioSteps_=30;

  static ble_uuid_any_t uuid(const char *text) { ble_uuid_any_t u{};ble_uuid_from_str(&u,text);return u; }
  void push(Kind kind,uint16_t connection,int32_t status=0,const uint8_t *data=nullptr,size_t length=0) {
    Event e{kind,uint8_t(min(length,sizeof(e.data))),connection,status,{}};
    if (data) memcpy(e.data,data,e.length);
    xQueueSend(queue_,&e,0);
  }
  bool current(uint16_t c) const { return connection_==int(c); }
  void failed(uint16_t c,int status) { push(Kind::SetupFailed,c,status); }
  static int onGap(ble_gap_event *e,void *) {
    ModuleLink &m=*self_;
    if (e->type==BLE_GAP_EVENT_CONNECT) {
      if (e->connect.status==0) m.connection_=e->connect.conn_handle;
      m.push(e->connect.status==0?Kind::Connected:Kind::Disconnected,e->connect.conn_handle,e->connect.status);
    } else if (e->type==BLE_GAP_EVENT_DISCONNECT) {
      m.connection_=-1;m.push(Kind::Disconnected,e->disconnect.conn.conn_handle,e->disconnect.reason);
    } else if (e->type==BLE_GAP_EVENT_NOTIFY_RX) {
      if (!m.current(e->notify_rx.conn_handle) || e->notify_rx.attr_handle!=m.stateHandle_ || OS_MBUF_PKTLEN(e->notify_rx.om)!=sizeof(LinkState)) return 0;
      uint8_t data[sizeof(LinkState)];uint16_t length=0;
      if (ble_hs_mbuf_to_flat(e->notify_rx.om,data,sizeof(data),&length)==0) m.push(Kind::Reply,e->notify_rx.conn_handle,0,data,length);
    }
    return 0;
  }
  static int onService(uint16_t c,const ble_gatt_error *e,const ble_gatt_svc *s,void *) {
    ModuleLink &m=*self_;
    if (!m.current(c)) return BLE_HS_EDONE;
    if (e->status==0) { m.first_=s->start_handle;m.last_=s->end_handle;return 0; }
    m.step_=2;
    if (e->status!=BLE_HS_EDONE || !m.first_) m.failed(c,e->status);
    else if (const int rc=ble_gattc_disc_all_dscs(c,m.first_,m.last_,onDescriptor,nullptr)) m.failed(c,rc);
    return 0;
  }
  static int onDescriptor(uint16_t c,const ble_gatt_error *e,uint16_t,const ble_gatt_dsc *d,void *) {
    ModuleLink &m=*self_;
    if (!m.current(c)) return BLE_HS_EDONE;
    if (e->status==0) {
      const uint16_t shortId=ble_uuid_u16(&d->uuid.u);
      if (!ble_uuid_cmp(&d->uuid.u,&m.session_.u)) { m.sessionHandle_=d->handle;m.previous_=0; }
      else if (!ble_uuid_cmp(&d->uuid.u,&m.command_.u)) { m.commandHandle_=d->handle;m.previous_=0; }
      else if (!ble_uuid_cmp(&d->uuid.u,&m.state_.u)) { m.stateHandle_=d->handle;m.previous_=d->handle; }
      else if (shortId==0x2803) m.previous_=0;
      else if (shortId==0x2902 && m.previous_) m.cccd_=d->handle;
      return 0;
    }
    static const uint8_t notify[2]={1,0};
    m.step_=3;
    if (e->status!=BLE_HS_EDONE || !m.sessionHandle_ || !m.commandHandle_ || !m.cccd_) m.failed(c,e->status);
    else if (const int rc=ble_gattc_write_flat(c,m.cccd_,notify,2,onSubscribed,nullptr)) m.failed(c,rc);
    return 0;
  }
  static int onSubscribed(uint16_t c,const ble_gatt_error *e,ble_gatt_attr *,void *) {
    ModuleLink &m=*self_;
    if (!m.current(c)) return 0;
    m.step_=4;
    if (e->status) m.failed(c,e->status);
    else if (const int rc=ble_gattc_read(c,m.sessionHandle_,onSession,nullptr)) m.failed(c,rc);
    return 0;
  }
  static int onSession(uint16_t c,const ble_gatt_error *e,ble_gatt_attr *a,void *) {
    ModuleLink &m=*self_;
    if (!m.current(c)) return 0;
    uint8_t data[sizeof(LinkSession)];uint16_t length=0;
    if (e->status || !a || OS_MBUF_PKTLEN(a->om)!=sizeof(data) || ble_hs_mbuf_to_flat(a->om,data,sizeof(data),&length)) m.failed(c,e->status?e->status:-1);
    else m.push(Kind::SetupDone,c,0,data,length);
    return 0;
  }
  static int onWritten(uint16_t,const ble_gatt_error *,ble_gatt_attr *,void *) { return 0; }  // the signed answer counts

  const char *stateName() const {
    if (!paired_) return "not_paired";
    return ready_?"ready":phase_==State::Off?"waiting":phase_==State::Connecting?"searching":"setup";
  }
  void setReady(bool ready,UsbConsole &out) {
    if (ready==ready_) return;
    ready_=ready;
    if (ready) { drive_.linked(!memcmp(lastNonce_,remote_.nonce,sizeof(lastNonce_)),millis());memcpy(lastNonce_,remote_.nonce,sizeof(lastNonce_)); }
    else drive_.unlinked();
    print(out);
  }
  void drop(uint32_t now) {
    if (connection_>=0) ble_gap_terminate(uint16_t(connection_.load()),BLE_ERR_REM_USER_CONN_TERM);
    else if (phase_==State::Connecting) ble_gap_conn_cancel();
    phase_=State::Off;retryAt_=now+1000;
  }
  void connect(uint32_t now) {
    ble_gap_conn_params p{};
    p.scan_itvl=160;p.scan_window=48;  // listens 30 ms of every 100 ms, the rest is for the iPhone
    p.itvl_min=24;p.itvl_max=40;p.latency=0;p.supervision_timeout=200;  // 30-50 ms, lost after 2 s
    first_=last_=sessionHandle_=commandHandle_=cccd_=previous_=0;stateHandle_=0;
    lastStatus_=ble_gap_connect(BLE_OWN_ADDR_RANDOM,&address_,30000,&p,onGap,nullptr);
    since_=now;
    if (lastStatus_==0) phase_=State::Connecting; else retryAt_=now+1000;
  }
  static bool parseAddress(const char *text,ble_addr_t &out) {
    if (strlen(text)!=17) return false;
    for (int i=0;i<6;++i) {
      const int high=hexDigit(text[3*i]),low=hexDigit(text[3*i+1]);
      if (high<0 || low<0 || (i<5 && text[3*i+2]!=':')) return false;
      out.val[5-i]=uint8_t(high*16+low);
    }
    out.type=BLE_ADDR_RANDOM;return (out.val[5]&0xC0)==0xC0;  // static random, as every nRF52
  }
public:
  bool begin(Preferences &store) {
    self_=this;
    queue_=xQueueCreate(16,sizeof(Event));
    const String address=store.getString("mod_addr","");
    radioSteps_=store.getUChar("mod_steps",30);
    DriveSettings saved;
    struct { uint32_t up,down;PressTimes times; } old;  // saved by 1.16.0
    const size_t size=store.getBytesLength("mod_drive");
    if (size==sizeof(saved)) store.getBytes("mod_drive",&saved,size);
    else if (size==sizeof(old) && store.getBytes("mod_drive",&old,size)==size) {
      saved.up=old.up;saved.down=old.down;saved.times=old.times;
      if (!saved.valid()) saved.keys[0]=saved.keys[1]=saved.keys[2]=saved.call=0;  // a default is taken by a volume key
    }
    if (saved.valid()) drive_.settings=saved;
    paired_=address.length()==17 && parseAddress(address.c_str(),address_) && store.getBytes("mod_key",key_,sizeof(key_))==sizeof(key_);
    if (paired_) strlcpy(addressText_,address.c_str(),sizeof(addressText_));
    return queue_!=nullptr;
  }
  bool paired() const { return paired_; }
  bool ready() const { return ready_; }
  bool takesKey(int key) const { return ready_ && drive_.settings.keys[key-1]; }
  void follow(int knob) { if (ready_) drive_.follow(knob,radioSteps_,millis()); }
  void print(UsbConsole &out) const {
    int8_t rssi=0;ble_gap_conn_desc d{};const int c=connection_;
    if (c>=0) { ble_gap_conn_rssi(uint16_t(c),&rssi);ble_gap_conn_find(uint16_t(c),&d); }
    out.printf("{\"type\":\"module\",\"state\":\"%s\",\"address\":\"%s\",\"radio_steps\":%d,\"connects\":%lu,\"replies\":%lu,\"queued\":%d,\"syncing\":%s,\"ohms\":[%lu,%lu],\"key_ohms\":[%lu,%lu,%lu],\"call_ohms\":%lu,\"sync_wait\":%u,\"times\":[%u,%u,%u],\"updating\":%s,\"last_status\":%ld,\"rssi\":%d,\"step\":%u,\"setup_ms\":%lu,\"interval\":%u,\"latency\":%u}\n",
      stateName(),addressText_,radioSteps_,(unsigned long)connects_,(unsigned long)replies_,drive_.pending(),drive_.syncing()?"true":"false",(unsigned long)drive_.settings.up,(unsigned long)drive_.settings.down,(unsigned long)drive_.settings.keys[0],(unsigned long)drive_.settings.keys[1],(unsigned long)drive_.settings.keys[2],(unsigned long)drive_.settings.call,drive_.settings.wait,drive_.settings.times.step,drive_.settings.times.rest,drive_.settings.times.gap,shown_.updating?"true":"false",(long)lastStatus_,rssi,unsigned(step_.load()),(unsigned long)setupMs_,d.conn_itvl,d.conn_latency);
  }
  // "module", "module_pair ADDRESS KEY", "module_forget", "module_steps N",
  // "module_ohms UP DOWN", "module_times STEP REST GAP" (ms), "module_defaults",
  // "module_call OHMS" (while the iPhone rings, 0 = off), "module_keys K1 K2 K3" (ohms for a
  // long press of keys 1-3, 0 = off), "module_wait MS",
  // "module_sync" (radio volume to the knob now), "module_hold volup|voldown|call|key1|key2|key3",
  // "module_test OHMS", "module_stop"
  bool handle(const char *line,Preferences &store,UsbConsole &out) {
    if (strncmp(line,"module",6)) return false;
    const auto error=[&](const char *text) { out.printf("{\"type\":\"error\",\"error\":\"%s\"}\n",text);return true; };
    if (!strcmp(line,"module")) { print(out);return true; }
    if (!strncmp(line,"module_pair ",12)) {
      ble_addr_t address;uint8_t key[kLinkKeySize];char text[18];
      strlcpy(text,line+12,sizeof(text));
      if (strlen(line)!=12+17+1+32 || line[29]!=' ' || !parseAddress(text,address) || !parseLinkKey(line+30,key)) return error("invalid_module_pair");
      if (store.putString("mod_addr",text)!=17 || store.putBytes("mod_key",key,sizeof(key))!=sizeof(key)) return error("module_save_failed");
      address_=address;memcpy(key_,key,sizeof(key));strlcpy(addressText_,text,sizeof(addressText_));
      paired_=true;drop(millis());setReady(false,out);print(out);return true;
    }
    if (!strcmp(line,"module_forget")) {
      store.remove("mod_addr");store.remove("mod_key");
      paired_=false;addressText_[0]='\0';memset(key_,0,sizeof(key_));memset(lastNonce_,0,sizeof(lastNonce_));drop(millis());ready_=false;drive_.unlinked();print(out);return true;
    }
    if (!strncmp(line,"module_steps ",13)) {
      const int steps=atoi(line+13);
      if (steps<10 || steps>63 || store.putUChar("mod_steps",uint8_t(steps))!=1) return error("invalid_module_steps");
      radioSteps_=steps;print(out);return true;
    }
    unsigned long a=0,b=0,g=0;int end=0;
    const auto save=[&](const DriveSettings &d) {
      if (!d.valid()) return error("invalid_module_settings");
      if (store.putBytes("mod_drive",&d,sizeof(d))!=sizeof(d)) return error("module_save_failed");
      drive_.stop();drive_.settings=d;print(out);return true;
    };
    DriveSettings next=drive_.settings;
    if (sscanf(line,"module_ohms %lu %lu%n",&a,&b,&end)==2 && !line[end]) { next.up=a;next.down=b;return save(next); }
    if (sscanf(line,"module_call %lu%n",&a,&end)==1 && !line[end]) { next.call=a;return save(next); }
    if (sscanf(line,"module_keys %lu %lu %lu%n",&a,&b,&g,&end)==3 && !line[end]) { next.keys[0]=a;next.keys[1]=b;next.keys[2]=g;return save(next); }
    if (sscanf(line,"module_wait %lu%n",&a,&end)==1 && !line[end]) { if (a>60000) return error("invalid_module_settings");next.wait=uint16_t(a);return save(next); }
    if (sscanf(line,"module_times %lu %lu %lu%n",&a,&b,&g,&end)==3 && !line[end]) {
      if (a>9999 || b>9999 || g>9999) return error("invalid_module_settings");
      next.times.step=uint16_t(a);next.times.rest=uint16_t(b);next.times.gap=uint16_t(g);return save(next);
    }
    if (!strcmp(line,"module_defaults")) return save(DriveSettings());
    if (sscanf(line,"module_test %lu%n",&a,&end)==1 && !line[end]) {
      if (!ready_) return error("module_not_connected");
      if (!DriveSettings::ohmsValid(a)) return error("invalid_ohms");
      drive_.test(a,millis());print(out);return true;
    }
    const bool up=!strcmp(line,"module_hold volup"),down=!strcmp(line,"module_hold voldown"),call=!strcmp(line,"module_hold call"),key=!strncmp(line,"module_hold key",15) && line[15]>='1' && line[15]<='3' && !line[16],sync=!strcmp(line,"module_sync"),stop=!strcmp(line,"module_stop");
    if (!up && !down && !call && !key && !sync && !stop) return error("unknown_command");
    if (!ready_) return error("module_not_connected");
    const uint32_t ohms=call?drive_.settings.call:key?drive_.settings.keys[line[15]-'1']:0;
    if ((call || key) && !ohms) return error("module_ohms_off");
    if (stop) drive_.stop();
    else if (sync) drive_.sync(millis());
    else if (call || key) drive_.test(ohms,millis(),PressQueue::kLearnMs);
    else drive_.learn(up?RadioKey::VolUp:RadioKey::VolDown,millis());
    print(out);return true;
  }
  // ringing: a call is waiting on the iPhone. key: 1-3 while held long, else 0.
  void tick(uint32_t now,bool ringing,int key,UsbConsole &out) {
    if (!queue_) return;
    Event e;
    while (xQueueReceive(queue_,&e,0)==pdTRUE) {
      if (e.kind==Kind::Disconnected) {
        lastStatus_=e.status;phase_=State::Off;retryAt_=now+(e.status==BLE_HS_ETIMEOUT?50:500);setReady(false,out);
      } else if (!current(e.connection)) continue;
      else if (e.kind==Kind::Connected) {
        phase_=State::Setup;since_=now;step_=1;++connects_;
        if (const int rc=ble_gattc_disc_svc_by_uuid(e.connection,&service_.u,onService,nullptr)) failed(e.connection,rc);
      } else if (e.kind==Kind::SetupFailed) { lastStatus_=e.status;drop(now); }
      else if (e.kind==Kind::SetupDone) {
        memcpy(&remote_,e.data,sizeof(remote_));sender_.begin(remote_.lastSequence,now);phase_=State::Active;step_=5;setupMs_=now-since_;
      } else if (e.kind==Kind::Reply && phase_==State::Active) {
        LinkState s;
        if (!linkOpen(e.data,e.length,'S',key_,remote_.nonce,s)) continue;
        shown_=s;++replies_;sender_.reply(s.sequence,now);setReady(true,out);
      }
    }
    if (!paired_) return;
    if (phase_==State::Off) { if (connection_<0 && int32_t(now-retryAt_)>=0) connect(now);return; }
    if (phase_==State::Setup && uint32_t(now-since_)>=10000) { drop(now);return; }
    if (phase_==State::Connecting && uint32_t(now-since_)>=35000) { drop(now);return; }
    if (phase_!=State::Active) return;
    if (sender_.lost(now)) { lastStatus_=-2;setReady(false,out);drop(now);return; }
    if (ready_) sender_.want(drive_.tick(now,sender_.released(),ringing,key));
    LinkCommand c;
    if (sender_.poll(now,c)) {
      linkSign(c,'C',key_,remote_.nonce);
      ble_gattc_write_flat(uint16_t(connection_.load()),commandHandle_,&c,sizeof(c),onWritten,nullptr);
    }
  }
};
