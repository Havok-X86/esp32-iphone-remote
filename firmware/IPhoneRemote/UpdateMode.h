#pragma once
#include <Arduino.h>
#include <BLE.h>
#include <Update.h>
#include <atomic>
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/stream_buffer.h"
#include "psa/crypto.h"
#include "PanelConfig.h"
#include "LampOutput.h"
#include "UpdateHeader.h"
#include "UpdateKey.h"
#include "UsbConsole.h"

// Separate boot mode for BLE firmware updates. HID is not started here, so the
// computer never pairs as a media host. Leaving the mode is always a reboot.
class UpdateMode {
  static constexpr uint32_t kRequestMagic=0x55504454;
  static constexpr uint32_t kWindowMs=300000,kDataTimeoutMs=10000,kIdleLinkMs=20000;
  static constexpr size_t kBufferSize=24576,kProgressStep=4096;
  static constexpr const char *kName="C6-Keypad-Update";
  static constexpr const char *kService="7a1c0001-5b0e-4c36-9d2f-c6b4e1a0f001";
  static constexpr const char *kControl="7a1c0002-5b0e-4c36-9d2f-c6b4e1a0f001";
  static constexpr const char *kData="7a1c0003-5b0e-4c36-9d2f-c6b4e1a0f001";
  static constexpr const char *kInfo="7a1c0004-5b0e-4c36-9d2f-c6b4e1a0f001";
  static inline uint32_t request_ __attribute__((section(".rtc_noinit")));

  UsbConsole &console_;
  const char *version_;
  BLEServer server_;
  BLECharacteristic control_;
  StreamBufferHandle_t buffer_=nullptr;
  uint8_t headerBytes_[sizeof(SignedUpdateHeader)]={};
  std::atomic<size_t> headerLength_{0};  // nonzero: header waiting for the loop
  std::atomic<bool> accepting_{false},lost_{false},disconnected_{false};
  std::atomic<uint32_t> queued_{0},size_{0};
  uint32_t written_=0,reported_=0,lastData_=0,lastActivity_=0,linkSince_=0;
  uint8_t block_[4096];

  static bool signatureValid(const SignedUpdateHeader &update) {
    if (psa_crypto_init()!=PSA_SUCCESS) return false;
    psa_key_attributes_t attributes=PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attributes,PSA_KEY_TYPE_ECC_PUBLIC_KEY(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&attributes,256);
    psa_set_key_usage_flags(&attributes,PSA_KEY_USAGE_VERIFY_MESSAGE);
    psa_set_key_algorithm(&attributes,PSA_ALG_ECDSA(PSA_ALG_SHA_256));
    psa_key_id_t key=0;
    if (psa_import_key(&attributes,kUpdatePublicKey,sizeof(kUpdatePublicKey),&key)!=PSA_SUCCESS) return false;
    const psa_status_t result=psa_verify_message(key,PSA_ALG_ECDSA(PSA_ALG_SHA_256),
      reinterpret_cast<const uint8_t*>(&update.header),sizeof(update.header),update.signature,sizeof(update.signature));
    psa_destroy_key(key);
    return result==PSA_SUCCESS;
  }
  void report(UpdateCode code,uint32_t value) {
    uint8_t data[5]={uint8_t(code),uint8_t(value),uint8_t(value>>8),uint8_t(value>>16),uint8_t(value>>24)};
    control_.notify(data,sizeof(data));
    if (code!=UpdateCode::Progress) console_.printf("{\"type\":\"update\",\"code\":%u,\"value\":%lu}\n",unsigned(code),(unsigned long)value);
  }
  void announce(bool ready) {
    console_.printf("{\"type\":\"update_mode\",\"ready\":%s,\"firmware\":\"%s\",\"window_s\":%lu}\n",ready?"true":"false",version_,(unsigned long)(kWindowMs/1000));
  }
  void stop() { accepting_=false;if (Update.isRunning()) Update.abort(); }
  void fail(UpdateCode code) { stop();report(code,written_); }
  void beginTransfer(size_t length) {
    stop();
    const esp_partition_t *partition=esp_ota_get_next_update_partition(nullptr);
    SignedUpdateHeader update;
    const UpdateCode check=checkUpdateHeader(headerBytes_,length,UpdateDevice::Keypad,partition?partition->size:0,update);
    if (check!=UpdateCode::Ready) { report(check,0);return; }
    if (!signatureValid(update)) { report(UpdateCode::BadSignature,0);return; }
    char hex[65];
    for (size_t i=0;i<32;++i) snprintf(hex+2*i,3,"%02x",update.header.sha256[i]);
    Update.clearError();
    if (!Update.begin(update.header.size) || !Update.setSHA256(hex)) { fail(UpdateCode::FlashError);return; }
    xStreamBufferReset(buffer_);
    written_=reported_=0;queued_=0;size_=update.header.size;lost_=false;lastData_=millis();
    accepting_=true;
    report(UpdateCode::Ready,update.header.size);
  }
  void transfer() {
    if (lost_.exchange(false)) { fail(UpdateCode::LostData);return; }
    const size_t count=xStreamBufferReceive(buffer_,block_,sizeof(block_),0);
    if (!count) { if (uint32_t(millis()-lastData_)>=kDataTimeoutMs) fail(UpdateCode::Timeout);return; }
    lastData_=lastActivity_=millis();
    if (Update.write(block_,count)!=count) { fail(UpdateCode::FlashError);return; }
    written_+=count;
    if (written_-reported_>=kProgressStep) { reported_=written_;report(UpdateCode::Progress,written_); }
    if (written_<size_) return;
    accepting_=false;
    if (!Update.end()) {  // checks SHA-256 and selects the new slot only on success
      const bool hash=Update.getError()==UPDATE_ERROR_SHA256;
      fail(hash?UpdateCode::HashMismatch:UpdateCode::FlashError);return;
    }
    report(UpdateCode::Done,written_);
    delay(1000);
    ESP.restart();
  }
  bool startBle() {
    if (!BLE.begin(kName)) return false;
    if (!BLE.setOwnAddress(BTAddress("C6:BD:A3:8E:96:5F")) || !BLE.setOwnAddressType(BTAddress::Type::Random)) return false;
    BLEServer &server=server_=BLE.createServer();
    server.onConnect([this](BLEServer &host,const BLEConnInfo &peer) {
      console_.println("{\"type\":\"update_connected\"}");
      host.updateConnParams(peer.getHandle(),BLEConnParams{6,12,0,400});  // 7.5-15 ms, 4 s timeout
      host.setDataLen(peer.getHandle(),251,2120);  // long radio packets
    });
    server.onDisconnect([this](BLEServer &,const BLEConnInfo &,uint8_t) { disconnected_=true; });
    BLEService service=server.createService(BLEUUID(kService));
    control_=service.createCharacteristic(BLEUUID(kControl),BLEProperty::Write|BLEProperty::Notify,BLEPermission::WriteOpen);
    BLECharacteristic data=service.createCharacteristic(BLEUUID(kData),BLEProperty::WriteNR,BLEPermission::WriteOpen);
    BLECharacteristic info=service.createCharacteristic(BLEUUID(kInfo),BLEProperty::Read,BLEPermission::ReadOpen);
    // A named String: the concatenation type would select the raw-bytes setValue<T>.
    const String description=String("{\"device\":\"keypad\",\"firmware\":\"")+version_+"\"}";
    info.setValue(description);
    control_.onWrite([this](BLECharacteristic &chr,const BLEConnInfo &) {
      size_t length=0;const uint8_t *value=chr.getValue(&length);
      if (!value || headerLength_) return;
      memcpy(headerBytes_,value,min(length,sizeof(headerBytes_)));
      headerLength_=length;
    });
    data.onWrite([this](BLECharacteristic &chr,const BLEConnInfo &) {
      if (!accepting_ || lost_) return;
      size_t length=0,count=0;const uint8_t *payload=nullptr;
      const uint8_t *value=chr.getValue(&length);
      if (!updateChunk(value,length,queued_,size_,payload,count) ||
          xStreamBufferSpacesAvailable(buffer_)<count || xStreamBufferSend(buffer_,payload,count,0)!=count) { lost_=true;return; }
      queued_+=count;
    });
    if (!server.start()) return false;
    BLEAdvertising advertising=BLE.getAdvertising();
    advertising.addServiceUUID(BLEUUID(kService));
    advertising.setName(kName);
    advertising.setScanResponse(true);
    return bool(advertising.start());
  }
public:
  UpdateMode(UsbConsole &console,const char *version):console_(console),version_(version) {}
  // One-shot: a later reboot or power cycle always returns to normal operation.
  static bool takeRequest() { const bool wanted=request_==kRequestMagic;request_=0;return wanted; }
  static bool imagePending() {
    esp_ota_img_states_t state;
    return esp_ota_get_state_partition(esp_ota_get_running_partition(),&state)==ESP_OK && state==ESP_OTA_IMG_PENDING_VERIFY;
  }
  static const char *slot() { return esp_ota_get_running_partition()->label; }
  static void rollbackIfPending() { if (imagePending()) esp_ota_mark_app_invalid_rollback_and_reboot(); }
  static void reboot() { request_=kRequestMagic;ESP.restart(); }
  [[noreturn]] void run() {
    buffer_=xStreamBufferCreate(kBufferSize,1);
    const bool ok=buffer_ && startBle();
    announce(ok);
    if (!ok) { delay(1000);ESP.restart(); }
    bool released=false;uint32_t pressedAt=0;
    lastActivity_=millis();
    for (;;) {
      const uint32_t now=millis();
      const bool phase=(now/300)%2;  // outer lamps alternate with the middle one
      for (size_t i=0;i<3;++i) lampWrite(kPanelPins,i,(i==1)!=phase?255:0);
      if (disconnected_.exchange(false)) { stop();headerLength_=0;BLE.startAdvertising(); }
      if (const size_t length=headerLength_) { lastActivity_=now;beginTransfer(length);headerLength_=0; }
      while (console_.available()>0) if (console_.read()=='\n') announce(true);
      // A crashed computer program can leave the link open and block everyone else.
      if (accepting_ || !server_.getConnectedCount()) linkSince_=now;
      else if (uint32_t(now-linkSince_)>=kIdleLinkMs) {
        linkSince_=now;
        for (const auto &peer : server_.getConnections()) server_.disconnect(peer.getHandle());
      }
      if (accepting_) transfer();
      else {
        const bool down=digitalRead(kPanelPins.switchPins[1])==(kPanelPins.switchesActiveLow?LOW:HIGH);
        if (!down) { released=true;pressedAt=0; }
        else if (released && !pressedAt) pressedAt=now|1;
        else if (released && uint32_t(now-pressedAt)>=50) ESP.restart();  // pause = exit
        if (uint32_t(now-lastActivity_)>=kWindowMs) ESP.restart();
      }
      delay(accepting_?1:5);
    }
  }
};
