#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <esp_mac.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "PanelLink.h"

// ESP-NOW transport to exactly one configured MAC. No router and no internet.
// The MAC filter prevents accidental control; it is not cryptographic security.
class EspNowLink {
  static constexpr uint8_t kChannel=1;
  static inline EspNowLink *instance_=nullptr;
  QueueHandle_t queue_=nullptr;
  uint8_t peer_[6]={};
  bool ready_=false;
  const char *error_="peer_not_configured";
  static void received(const esp_now_recv_info_t *info,const uint8_t *data,int length) {
    EspNowLink *self=instance_;
    LinkPacket packet;
    if (!self || !self->ready_ || !info || length<0 || std::memcmp(info->src_addr,self->peer_,6)!=0) return;
    if (parsePacket(data,size_t(length),packet)) xQueueSend(self->queue_,&packet,0);
  }
  bool fail(const char *error) { error_=error;return false; }
public:
  bool begin(const uint8_t (&peer)[6]) {
    if (!queue_) {
      queue_=xQueueCreate(8,sizeof(LinkPacket));
      if (!queue_) return fail("queue_failed");
    }
    if (!instance_) {
      if (!WiFi.mode(WIFI_STA)) return fail("wifi_failed");
      if (esp_wifi_set_channel(kChannel,WIFI_SECOND_CHAN_NONE)!=ESP_OK) return fail("channel_failed");
      if (esp_now_init()!=ESP_OK) return fail("espnow_failed");
      if (esp_now_register_recv_cb(received)!=ESP_OK) { esp_now_deinit();return fail("callback_failed"); }
      instance_=this;
    }
    if (ready_) { ready_=false;esp_now_del_peer(peer_); }
    esp_now_peer_info_t info={};
    std::memcpy(info.peer_addr,peer,6);
    info.channel=kChannel;info.ifidx=WIFI_IF_STA;info.encrypt=false;
    if (esp_now_add_peer(&info)!=ESP_OK) return fail("peer_failed");
    std::memcpy(peer_,peer,6);
    xQueueReset(queue_);
    ready_=true;error_="none";return true;
  }
  bool ready() const { return ready_; }
  const char *error() const { return error_; }
  bool send(const LinkPacket &packet) {
    return ready_ && esp_now_send(peer_,reinterpret_cast<const uint8_t*>(&packet),sizeof(packet))==ESP_OK;
  }
  bool receive(LinkPacket &packet) { return queue_ && xQueueReceive(queue_,&packet,0)==pdTRUE; }
  static String ownMac() {
    uint8_t m[6]={};esp_read_mac(m,ESP_MAC_WIFI_STA);
    char text[18];snprintf(text,sizeof(text),"%02X:%02X:%02X:%02X:%02X:%02X",m[0],m[1],m[2],m[3],m[4],m[5]);
    return String(text);
  }
};
