#pragma once
#include <Arduino.h>
#include <atomic>
#include <host/ble_hs.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "CallGuard.h"
#include "UsbConsole.h"
// Client of the iPhone's Apple Notification Center Service, used for incoming
// calls only. It never asks for names, numbers or texts. The iPhone offers the
// service once "Share System Notifications" is allowed for this keypad.
class AppleCalls {
  enum class State : uint8_t { Off, Busy, Ready, Absent, Failed };
  enum class Kind : uint8_t { Notification, Setup, Declined };
  struct Event { Kind kind;uint8_t length;int32_t status;uint8_t data[8]; };
  static inline AppleCalls *self_=nullptr;
  // UUIDs are little-endian here.
  const ble_uuid128_t service_=BLE_UUID128_INIT(0xD0,0x00,0x2D,0x12,0x1E,0x4B,0x0F,0xA4,0x99,0x4E,0xCE,0xB5,0x31,0xF4,0x05,0x79);
  const ble_uuid128_t source_=BLE_UUID128_INIT(0xBD,0x1D,0xA2,0x99,0xE6,0x25,0x58,0x8C,0xD9,0x42,0x01,0x63,0x0D,0x12,0xBF,0x9F);
  const ble_uuid128_t control_=BLE_UUID128_INIT(0xD9,0xD9,0xAA,0xFD,0xBD,0x9B,0x21,0x98,0xA8,0x49,0xE1,0x45,0xF3,0xD8,0xD1,0x69);
  ble_gap_event_listener listener_{};
  QueueHandle_t queue_=nullptr;
  std::atomic<State> state_{State::Off};
  std::atomic<int> connection_{-1};
  std::atomic<uint16_t> sourceHandle_{0};
  uint16_t first_=0,last_=0,controlHandle_=0,sourceCccd_=0,previous_=0;
  uint32_t lastTry_=0;
  bool tried_=false;
  State reported_=State::Off;
  CallGuard guard_;

  void push(Kind kind,int32_t status,const uint8_t *data=nullptr,size_t length=0) {
    Event event{kind,uint8_t(min(length,sizeof(event.data))),status,{}};
    if (data) memcpy(event.data,data,event.length);
    xQueueSend(queue_,&event,0);
  }
  void finish(State state,int status) { state_=state;push(Kind::Setup,status); }
  bool current(uint16_t connection) const { return connection_==int(connection); }
  static int onService(uint16_t c,const ble_gatt_error *e,const ble_gatt_svc *s,void *) {
    AppleCalls &m=*self_;
    if (!m.current(c)) return BLE_HS_EDONE;
    if (e->status==0) { m.first_=s->start_handle;m.last_=s->end_handle;return 0; }
    if (e->status!=BLE_HS_EDONE) m.finish(State::Failed,e->status);
    else if (!m.first_) m.finish(State::Absent,0);
    else if (const int rc=ble_gattc_disc_all_dscs(c,m.first_,m.last_,onDescriptor,nullptr)) m.finish(State::Failed,rc);
    return 0;
  }
  // Lists every attribute; a CCCD (0x2902) belongs to the value handle before it.
  static int onDescriptor(uint16_t c,const ble_gatt_error *e,uint16_t,const ble_gatt_dsc *d,void *) {
    AppleCalls &m=*self_;
    if (!m.current(c)) return BLE_HS_EDONE;
    if (e->status==0) {
      const uint16_t shortId=ble_uuid_u16(&d->uuid.u);
      if (!ble_uuid_cmp(&d->uuid.u,&m.source_.u)) { m.sourceHandle_=d->handle;m.previous_=d->handle; }
      else if (!ble_uuid_cmp(&d->uuid.u,&m.control_.u)) { m.controlHandle_=d->handle;m.previous_=0; }
      else if (shortId==0x2803) m.previous_=0;
      else if (shortId==0x2902 && m.previous_ && m.previous_==m.sourceHandle_) m.sourceCccd_=d->handle;
      return 0;
    }
    static const uint8_t notify[2]={1,0};
    if (e->status!=BLE_HS_EDONE || !m.sourceCccd_ || !m.controlHandle_) m.finish(State::Failed,e->status);
    else if (const int rc=ble_gattc_write_flat(c,m.sourceCccd_,notify,2,onSubscribed,nullptr)) m.finish(State::Failed,rc);
    return 0;
  }
  static int onSubscribed(uint16_t c,const ble_gatt_error *e,ble_gatt_attr *,void *) {
    AppleCalls &m=*self_;
    if (m.current(c)) m.finish(e->status?State::Failed:State::Ready,e->status);
    return 0;
  }
  static int onDeclined(uint16_t,const ble_gatt_error *e,ble_gatt_attr *,void *) { self_->push(Kind::Declined,e->status);return 0; }
  static int onGap(ble_gap_event *event,void *) {
    AppleCalls &m=*self_;
    if (event->type!=BLE_GAP_EVENT_NOTIFY_RX || !m.current(event->notify_rx.conn_handle)) return 0;
    if (!m.sourceHandle_ || event->notify_rx.attr_handle!=m.sourceHandle_) return 0;
    uint8_t data[8];uint16_t length=0;
    if (OS_MBUF_PKTLEN(event->notify_rx.om)<sizeof(data)) return 0;
    if (ble_hs_mbuf_to_flat(event->notify_rx.om,data,sizeof(data),&length)==0) m.push(Kind::Notification,0,data,length);
    return 0;
  }
  const char *stateName() const {
    switch (state_.load()) { case State::Busy:return "setup";case State::Ready:return "ready";case State::Absent:return "not_offered";case State::Failed:return "failed";default:return "off"; }
  }
  void reset() { connection_=-1;state_=State::Off;sourceHandle_=0;first_=last_=controlHandle_=sourceCccd_=previous_=0;guard_.reset(); }
public:
  bool begin() {
    self_=this;
    queue_=xQueueCreate(24,sizeof(Event));
    return queue_ && ble_gap_event_listener_register(&listener_,onGap,nullptr)==0;
  }
  bool ringing() const { return guard_.ringing(); }
  void print(UsbConsole &out) const { out.printf("{\"type\":\"calls\",\"state\":\"%s\",\"decline_after_ms\":%lu}\n",stateName(),(unsigned long)CallGuard::kRingMs); }
  // phone: handle of the ready phone, or -1. free: no other GATT setup is running.
  void tick(int phone,bool free,uint32_t now,UsbConsole &out) {
    if (!queue_) return;
    if (phone!=connection_ && connection_>=0) { reset();xQueueReset(queue_);tried_=false;reported_=State::Off; }
    if (phone<0) return;
    // Keeps trying: the service appears when notifications are allowed later.
    const State state=state_;
    if (free && state!=State::Busy && state!=State::Ready && (!tried_ || uint32_t(now-lastTry_)>=30000)) {
      reset();xQueueReset(queue_);tried_=true;lastTry_=now;connection_=phone;state_=State::Busy;
      if (const int rc=ble_gattc_disc_svc_by_uuid(uint16_t(phone),&service_.u,onService,nullptr)) finish(State::Failed,rc);
    }
    Event event;
    while (xQueueReceive(queue_,&event,0)==pdTRUE) {
      if (event.kind==Kind::Notification) {
        const auto change=guard_.event(event.data,event.length,now);
        if (change!=CallGuard::Change::None) out.printf("{\"type\":\"call\",\"state\":\"%s\"}\n",change==CallGuard::Change::Ringing?"ringing":"ended");
      } else if (event.kind==Kind::Setup) {
        if (state_!=reported_) { reported_=state_;out.printf("{\"type\":\"calls_setup\",\"state\":\"%s\",\"status\":%ld}\n",stateName(),(long)event.status); }
      } else {
        out.printf("{\"type\":\"call\",\"state\":\"%s\",\"status\":%ld}\n",event.status==0?"declined":"decline_failed",(long)event.status);
      }
    }
    uint8_t command[6];
    if (state_==State::Ready && guard_.due(now,command))
      if (const int rc=ble_gattc_write_flat(uint16_t(phone),controlHandle_,command,sizeof(command),onDeclined,nullptr)) push(Kind::Declined,rc);
  }
};
