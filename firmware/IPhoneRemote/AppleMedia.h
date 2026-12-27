#pragma once
#include <Arduino.h>
#include <atomic>
#include <host/ble_hs.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "UsbConsole.h"
// Client of the iPhone's Apple Media Service over the existing HID connection.
// The iPhone reports which commands the current player supports.
class AppleMedia {
public:
  static constexpr uint8_t kLike=11;
private:
  enum class State : uint8_t { Off, Busy, Ready, Absent, Failed };
  enum class Kind : uint8_t { Commands, Entity, Setup, CommandResult };
  struct Event { Kind kind;uint8_t length;int32_t status;uint8_t data[160]; };
  static inline AppleMedia *self_=nullptr;
  // UUIDs are little-endian here.
  const ble_uuid128_t service_=BLE_UUID128_INIT(0xDC,0xF8,0x55,0xAD,0x02,0xC5,0xF4,0x8E,0x3A,0x43,0x36,0x0F,0x2B,0x50,0xD3,0x89);
  const ble_uuid128_t remote_=BLE_UUID128_INIT(0xC2,0x51,0xCA,0xF7,0x56,0x0E,0xDF,0xB8,0x8A,0x4A,0xB1,0x57,0xD8,0x81,0x3C,0x9B);
  const ble_uuid128_t update_=BLE_UUID128_INIT(0x02,0xC1,0x96,0xBA,0x92,0xBB,0x0C,0x9A,0x1F,0x41,0x8D,0x80,0xCE,0xAB,0x7C,0x2F);
  ble_gap_event_listener listener_{};
  QueueHandle_t queue_=nullptr;
  std::atomic<State> state_{State::Off};
  std::atomic<int> connection_{-1};
  uint16_t first_=0,last_=0,remoteHandle_=0,updateHandle_=0,remoteCccd_=0,updateCccd_=0,previous_=0;
  uint8_t step_=0,attempts_=0;
  uint32_t readySince_=0,lastTry_=0;
  uint16_t supported_=0;  // bit per command
  char player_[40]="",volume_[12]="",artist_[100]="",title_[140]="";
  int8_t playing_=-1;  // -1 unknown, 0 paused, 1 playing

  void push(Kind kind,int32_t status,const uint8_t *data=nullptr,size_t length=0) {
    Event event{kind,uint8_t(min(length,sizeof(event.data))),status,{}};
    if (data) memcpy(event.data,data,event.length);
    xQueueSend(queue_,&event,0);
  }
  void finish(State state,int status) { state_=state;push(Kind::Setup,status); }
  bool current(uint16_t connection) const { return connection_==int(connection); }
  static int onService(uint16_t c,const ble_gatt_error *e,const ble_gatt_svc *s,void *) {
    AppleMedia &m=*self_;
    if (!m.current(c)) return BLE_HS_EDONE;
    if (e->status==0) { m.first_=s->start_handle;m.last_=s->end_handle;return 0; }
    if (e->status!=BLE_HS_EDONE) m.finish(State::Failed,e->status);
    else if (!m.first_) m.finish(State::Absent,0);
    else if (const int rc=ble_gattc_disc_all_dscs(c,m.first_,m.last_,onDescriptor,nullptr)) m.finish(State::Failed,rc);
    return 0;
  }
  // Lists every attribute; a CCCD (0x2902) belongs to the value handle before it.
  static int onDescriptor(uint16_t c,const ble_gatt_error *e,uint16_t,const ble_gatt_dsc *d,void *) {
    AppleMedia &m=*self_;
    if (!m.current(c)) return BLE_HS_EDONE;
    if (e->status==0) {
      if (!ble_uuid_cmp(&d->uuid.u,&m.remote_.u)) m.remoteHandle_=m.previous_=d->handle;
      else if (!ble_uuid_cmp(&d->uuid.u,&m.update_.u)) m.updateHandle_=m.previous_=d->handle;
      else if (ble_uuid_u16(&d->uuid.u)==0x2803) m.previous_=0;
      else if (ble_uuid_u16(&d->uuid.u)==0x2902) {
        if (m.previous_ && m.previous_==m.remoteHandle_) m.remoteCccd_=d->handle;
        if (m.previous_ && m.previous_==m.updateHandle_) m.updateCccd_=d->handle;
      }
      return 0;
    }
    if (e->status!=BLE_HS_EDONE || !m.remoteCccd_ || !m.updateCccd_) m.finish(State::Failed,e->status);
    else { m.step_=0;m.nextWrite(c); }
    return 0;
  }
  void nextWrite(uint16_t c) {
    static const uint8_t notify[2]={1,0},player[4]={0,0,1,2},track[3]={2,0,2};  // player: name, playback, volume; track: artist, title
    int rc=0;
    if (step_==0) rc=ble_gattc_write_flat(c,remoteCccd_,notify,2,onSetupWrite,nullptr);
    else if (step_==1) rc=ble_gattc_write_flat(c,updateCccd_,notify,2,onSetupWrite,nullptr);
    else if (step_==2) rc=ble_gattc_write_flat(c,updateHandle_,player,4,onSetupWrite,nullptr);
    else if (step_==3) rc=ble_gattc_write_flat(c,updateHandle_,track,3,onSetupWrite,nullptr);
    else { finish(State::Ready,0);return; }
    if (rc) finish(State::Failed,rc);
  }
  static int onSetupWrite(uint16_t c,const ble_gatt_error *e,ble_gatt_attr *,void *) {
    AppleMedia &m=*self_;
    if (!m.current(c)) return 0;
    if (e->status) m.finish(State::Failed,e->status);
    else { ++m.step_;m.nextWrite(c); }
    return 0;
  }
  static int onCommandWrite(uint16_t,const ble_gatt_error *e,ble_gatt_attr *,void *) { self_->push(Kind::CommandResult,e->status);return 0; }
  static int onGap(ble_gap_event *event,void *) {
    AppleMedia &m=*self_;
    if (event->type!=BLE_GAP_EVENT_NOTIFY_RX || !m.current(event->notify_rx.conn_handle)) return 0;
    const uint16_t handle=event->notify_rx.attr_handle;
    if (!handle || (handle!=m.remoteHandle_ && handle!=m.updateHandle_)) return 0;
    uint8_t data[160];uint16_t length=0;
    const uint16_t wanted=min<uint16_t>(OS_MBUF_PKTLEN(event->notify_rx.om),sizeof(data));
    if (ble_hs_mbuf_to_flat(event->notify_rx.om,data,wanted,&length)==0) m.push(handle==m.remoteHandle_?Kind::Commands:Kind::Entity,0,data,length);
    return 0;
  }
  static void copyText(char *out,size_t size,const uint8_t *data,size_t length) {
    size_t n=0;
    for (size_t i=0;i<length && n+1<size;++i) if (data[i]>=32 && data[i]!='"' && data[i]!='\\') out[n++]=char(data[i]);
    out[n]='\0';
  }
  const char *stateName() const {
    switch (state_.load()) { case State::Busy:return "setup";case State::Ready:return "ready";case State::Absent:return "not_offered";case State::Failed:return "failed";default:return "off"; }
  }
  void reset() { connection_=-1;state_=State::Off;first_=last_=remoteHandle_=updateHandle_=remoteCccd_=updateCccd_=previous_=0;supported_=0;playing_=-1;player_[0]=volume_[0]=artist_[0]=title_[0]='\0'; }
public:
  // 0..16, or -1 while the iPhone has not reported it.
  int volumeLevel() const { return state_==State::Ready && volume_[0]?constrain(int(lroundf(strtof(volume_,nullptr)*16)),0,16):-1; }
  bool begin() {
    self_=this;
    queue_=xQueueCreate(12,sizeof(Event));
    return queue_ && ble_gap_event_listener_register(&listener_,onGap,nullptr)==0;
  }
  // True when setup has ended for good, so another client may use the link.
  bool settled() const { const State s=state_;return s==State::Ready || ((s==State::Absent||s==State::Failed) && attempts_>=3); }
  bool supports(uint8_t id) const { return state_==State::Ready && (supported_>>id)&1; }
  // Accepted for sending; the write result follows as a "like" event.
  bool send(uint8_t id) {
    return supports(id) && ble_gattc_write_flat(uint16_t(connection_.load()),remoteHandle_,&id,1,onCommandWrite,nullptr)==0;
  }
  void print(UsbConsole &out) const {
    char list[64]="";size_t n=0;
    for (int i=0;i<14;++i) if ((supported_>>i)&1) n+=snprintf(list+n,sizeof(list)-n,"%s%d",n?",":"",i);
    out.printf("{\"type\":\"media\",\"state\":\"%s\",\"player\":\"%s\",\"volume\":\"%s\",\"playing\":%d,\"artist\":\"%s\",\"title\":\"%s\",\"commands\":[%s],\"like\":%s}\n",stateName(),player_,volume_,playing_,artist_,title_,list,supports(kLike)?"true":"false");
  }
  // phone: handle of the ready phone, or -1.
  void tick(int phone,uint32_t now,UsbConsole &out) {
    if (!queue_) return;
    if (phone!=connection_ && connection_>=0) { reset();attempts_=0;readySince_=0; }
    if (phone<0) { readySince_=0;return; }
    if (!readySince_) { readySince_=now|1;attempts_=0; }
    if ((state_==State::Off && uint32_t(now-readySince_)>=1000) ||
        ((state_==State::Failed||state_==State::Absent) && attempts_<3 && uint32_t(now-lastTry_)>=10000)) {
      reset();xQueueReset(queue_);++attempts_;lastTry_=now;connection_=phone;state_=State::Busy;
      if (const int rc=ble_gattc_disc_svc_by_uuid(uint16_t(phone),&service_.u,onService,nullptr)) finish(State::Failed,rc);
    }
    Event event;
    while (xQueueReceive(queue_,&event,0)==pdTRUE) {
      if (event.kind==Kind::Commands) {
        supported_=0;
        for (size_t i=0;i<event.length;++i) if (event.data[i]<14) supported_|=uint16_t(1u<<event.data[i]);
        print(out);
      } else if (event.kind==Kind::Entity) {
        if (event.length<3) continue;
        const uint8_t entity=event.data[0],attribute=event.data[1];
        const uint8_t *text=event.data+3;const size_t length=event.length-3;
        if (entity==0 && attribute==0) copyText(player_,sizeof(player_),text,length);
        else if (entity==0 && attribute==1) playing_=length?text[0]!='0':-1;  // "state,rate,elapsed"
        else if (entity==0 && attribute==2) copyText(volume_,sizeof(volume_),text,length);
        else if (entity==2 && attribute==0) copyText(artist_,sizeof(artist_),text,length);
        else if (entity==2 && attribute==2) copyText(title_,sizeof(title_),text,length);
        else continue;
        print(out);
      } else if (event.kind==Kind::Setup) {
        out.printf("{\"type\":\"media_setup\",\"state\":\"%s\",\"status\":%ld}\n",stateName(),(long)event.status);
      } else {
        out.printf("{\"type\":\"like\",\"ok\":%s,\"status\":%ld}\n",event.status==0?"true":"false",(long)event.status);
      }
    }
  }
};
