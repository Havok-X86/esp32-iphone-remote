#pragma once
#include <bluefruit.h>
#include "stream_buffer.h"
#include "Storage.h"
#include "UpdateHeader.h"
#include "UpdateKey.h"
extern "C" {
#include "src/uECC/uECC.h"
}
// Signed update into the slot that is not running. The same protocol as the
// keypad (UpdateMode.h), but always available: this board sits behind the radio.
class UpdateReceiver {
  static constexpr size_t kBufferSize=24576,kProgressStep=4096;
  static constexpr uint32_t kDataTimeoutMs=10000;
  static inline UpdateReceiver *self_=nullptr;
  BLEService service_{"7a1c0001-5b0e-4c36-9d2f-c6b4e1a0f001"};
  BLECharacteristic control_{"7a1c0002-5b0e-4c36-9d2f-c6b4e1a0f001"},data_{"7a1c0003-5b0e-4c36-9d2f-c6b4e1a0f001"},info_{"7a1c0004-5b0e-4c36-9d2f-c6b4e1a0f001"};
  StreamBufferHandle_t buffer_=nullptr;
  uint8_t header_[sizeof(SignedUpdateHeader)],block_[1024];
  volatile size_t headerLength_=0;
  volatile uint16_t headerFrom_=BLE_CONN_HANDLE_INVALID,peer_=BLE_CONN_HANDLE_INVALID;
  volatile bool accepting_=false,lost_=false;
  volatile uint32_t queued_=0,size_=0;
  uint32_t written_=0,reported_=0,lastData_=0;
  SignedUpdateHeader update_;

  static void onControl(uint16_t conn,BLECharacteristic*,uint8_t *data,uint16_t length) {
    UpdateReceiver &u=*self_;
    if (u.headerLength_ || (u.accepting_ && conn!=u.peer_)) return;
    u.headerFrom_=conn;
    memcpy(u.header_,data,min<size_t>(length,sizeof(u.header_)));u.headerLength_=length?length:1;
  }
  static void onData(uint16_t conn,BLECharacteristic*,uint8_t *data,uint16_t length) {
    UpdateReceiver &u=*self_;
    if (!u.accepting_ || u.lost_ || conn!=u.peer_) return;
    const uint8_t *payload=nullptr;size_t count=0;
    if (!updateChunk(data,length,u.queued_,u.size_,payload,count) || xStreamBufferSpacesAvailable(u.buffer_)<count ||
        xStreamBufferSend(u.buffer_,payload,count,0)!=count) { u.lost_=true;return; }
    u.queued_=u.queued_+count;
  }
  void report(UpdateCode code,uint32_t value) {
    uint8_t out[5]={uint8_t(code),uint8_t(value),uint8_t(value>>8),uint8_t(value>>16),uint8_t(value>>24)};
    control_.notify(peer_,out,sizeof(out));
    if (code!=UpdateCode::Progress) Serial.printf("{\"type\":\"update\",\"code\":%u,\"value\":%lu}\n",unsigned(code),(unsigned long)value);
  }
  void fail(UpdateCode code) { accepting_=false;report(code,written_); }
  bool signatureValid() const {
    uint8_t digest[32];Sha256::of(&update_.header,sizeof(update_.header),digest);
    return uECC_verify(kUpdatePublicKey+1,digest,sizeof(digest),update_.signature,uECC_secp256r1())==1;
  }
  void start(size_t length) {
    accepting_=false;peer_=headerFrom_;
    const uint32_t slot=1-Storage::runningSlot();
    const UpdateCode check=Storage::pending()?UpdateCode::FlashError:checkUpdateHeader(header_,length,UpdateDevice::RadioModule,kSlotSize,update_,uint16_t(slot+1));
    if (check!=UpdateCode::Ready) { report(check,0);return; }
    if (!signatureValid()) { report(UpdateCode::BadSignature,0);return; }
    if (BLEConnection *c=Bluefruit.Connection(peer_)) { c->requestConnectionParameter(12);c->requestDataLengthUpdate(); }
    xStreamBufferReset(buffer_);
    written_=reported_=0;queued_=0;size_=update_.header.size;lost_=false;lastData_=millis();
    accepting_=true;report(UpdateCode::Ready,size_);
  }
  void transfer() {
    if (lost_) { fail(UpdateCode::LostData);return; }
    const size_t count=xStreamBufferReceive(buffer_,block_,sizeof(block_),0);
    if (!count) { if (uint32_t(millis()-lastData_)>=kDataTimeoutMs) fail(UpdateCode::Timeout);return; }
    lastData_=millis();
    const uint32_t slot=1-Storage::runningSlot(),base=kSlotAddr[slot];
    if (flash_nrf5x_write(base+written_,block_,count)!=int(count)) { fail(UpdateCode::FlashError);return; }
    written_+=count;
    if (written_-reported_>=kProgressStep) { reported_=written_;report(UpdateCode::Progress,written_); }
    if (written_<size_) return;
    accepting_=false;flash_nrf5x_flush();
    uint8_t digest[32];Sha256::of(reinterpret_cast<const void*>(base),size_,digest);
    if (memcmp(digest,update_.header.sha256,32)) { fail(UpdateCode::HashMismatch);return; }
    const uint32_t *vectors=reinterpret_cast<const uint32_t*>(base);
    if (!slotBootable(slot,vectors[0],vectors[1]) || !Storage::select(slot)) { fail(UpdateCode::FlashError);return; }
    report(UpdateCode::Done,written_);
    delay(1000);NVIC_SystemReset();
  }
public:
  bool begin(const char *version) {
    self_=this;
    buffer_=xStreamBufferCreate(kBufferSize,1);
    if (!buffer_ || service_.begin()!=ERROR_NONE) return false;
    control_.setProperties(CHR_PROPS_WRITE|CHR_PROPS_NOTIFY);control_.setPermission(SECMODE_OPEN,SECMODE_OPEN);
    control_.setMaxLen(sizeof(SignedUpdateHeader));control_.setWriteCallback(onControl,false);
    data_.setProperties(CHR_PROPS_WRITE_WO_RESP);data_.setPermission(SECMODE_NO_ACCESS,SECMODE_OPEN);
    data_.setMaxLen(244);data_.setWriteCallback(onData,false);
    char text[80];
    const int n=snprintf(text,sizeof(text),"{\"device\":\"radio_module\",\"firmware\":\"%s\",\"slot\":\"%c\"}",version,'a'+int(Storage::runningSlot()));
    info_.setProperties(CHR_PROPS_READ);info_.setPermission(SECMODE_OPEN,SECMODE_NO_ACCESS);info_.setFixedLen(n);
    if (control_.begin()!=ERROR_NONE || data_.begin()!=ERROR_NONE || info_.begin()!=ERROR_NONE) return false;
    info_.write(text,n);return true;
  }
  bool active() const { return accepting_; }
  uint16_t peer() const { return accepting_?peer_:uint16_t(BLE_CONN_HANDLE_INVALID); }
  bool requested() const { return headerLength_!=0; }
  void disconnected(uint16_t conn) { if (accepting_ && conn==peer_) accepting_=false; }
  void tick() {
    if (const size_t length=headerLength_) { start(length);headerLength_=0; }
    if (accepting_) transfer();
  }
};
