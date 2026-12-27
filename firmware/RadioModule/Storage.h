#pragma once
#include <Arduino.h>
#include "flash/flash_nrf5x.h"
#include "FlashMap.h"
#include "PanelLink.h"
// Slot records and the link key. Needs a running SoftDevice.
class Storage {
  struct Settings { uint32_t magic;uint8_t key[kLinkKeySize];uint32_t check; };
  static constexpr uint32_t kSettingsMagic=0x314B4C52;
  static uint32_t checkOf(const Settings &s) { uint8_t d[32];Sha256::of(&s,offsetof(Settings,check),d);uint32_t v;memcpy(&v,d,4);return v; }
  static const SlotRecord &record(int i) { return *reinterpret_cast<const SlotRecord*>(kRecordAddr[i]); }
  static bool save(uint32_t address,const void *data,size_t length) {
    flash_nrf5x_write(address,data,length);flash_nrf5x_flush();
    return !memcmp(reinterpret_cast<const void*>(address),data,length);
  }
public:
  static uint32_t runningSlot() { return reinterpret_cast<uint32_t>(&Storage::runningSlot)>=kSlotAddr[1]?1:0; }
  static int newest() { return newestRecord(record(0),record(1)); }
  // True while the new program is on trial.
  static bool pending() { const int n=newest();return n>=0 && record(n).slot==runningSlot() && record(n).confirmed==kErased; }
  static bool confirm() {
    const int n=newest();if (n<0) return false;
    SlotRecord r=record(n);r.confirmed=0;return save(kRecordAddr[n],&r,sizeof(r));
  }
  // The current record stays valid until the new one is complete.
  static bool select(uint32_t slot) {
    const int n=newest(),target=n==0?1:0;
    if (n<0) {  // first update: remember what runs now
      SlotRecord now=makeRecord(1,runningSlot());now.tried=now.confirmed=0;
      if (!save(kRecordAddr[1],&now,sizeof(now))) return false;
      const SlotRecord next=makeRecord(2,slot);return save(kRecordAddr[0],&next,sizeof(next));
    }
    const SlotRecord next=makeRecord(record(n).sequence+1,slot);return save(kRecordAddr[target],&next,sizeof(next));
  }
  static bool loadKey(uint8_t (&key)[kLinkKeySize]) {
    Settings s;memcpy(&s,reinterpret_cast<const void*>(kSettingsAddr),sizeof(s));
    if (s.magic!=kSettingsMagic || s.check!=checkOf(s)) return false;
    memcpy(key,s.key,sizeof(s.key));return true;
  }
  static bool saveKey(const uint8_t (&key)[kLinkKeySize]) {
    Settings s{};s.magic=kSettingsMagic;memcpy(s.key,key,sizeof(s.key));s.check=checkOf(s);return save(kSettingsAddr,&s,sizeof(s));
  }
};
