#pragma once
#include <cstdint>
#include <cstring>
// Flash of the XIAO nRF52840 after the SoftDevice (S140 7.3.0). Shared by the
// loader and the program. 0xED000..0xF4000 belongs to the Bluefruit file system.
inline constexpr uint32_t kLoaderAddr=0x27000;    // one page, never updated over BLE
inline constexpr uint32_t kRecordAddr[2]={0x28000,0x29000};
inline constexpr uint32_t kSlotAddr[2]={0x2A000,0x8B000};  // the linker scripts use the same
inline constexpr uint32_t kSlotSize=0x61000;
inline constexpr uint32_t kSettingsAddr=0xEC000;
static_assert(kSlotAddr[0]+kSlotSize==kSlotAddr[1] && kSlotAddr[1]+kSlotSize==kSettingsAddr,"Slots are adjacent");

// Which slot starts. The newest valid record counts. tried and confirmed start
// erased; the loader clears tried before the first start, the program clears
// confirmed once it has run well. Tried but not confirmed = go back.
struct SlotRecord { uint32_t magic,sequence,slot,check,tried,confirmed; };
inline constexpr uint32_t kRecordMagic=0x4C533643,kErased=0xFFFFFFFF;
inline uint32_t recordCheck(const SlotRecord &r) { return ~(r.magic^(r.sequence*0x9E3779B1u)^(r.slot<<7)); }
inline bool recordValid(const SlotRecord &r) { return r.magic==kRecordMagic && r.slot<2 && r.check==recordCheck(r); }
inline SlotRecord makeRecord(uint32_t sequence,uint32_t slot) {
  SlotRecord r{kRecordMagic,sequence,slot,0,kErased,kErased};r.check=recordCheck(r);return r;
}
// Index of the newest valid record, or -1.
inline int newestRecord(const SlotRecord &a,const SlotRecord &b) {
  const bool x=recordValid(a),y=recordValid(b);
  if (x && y) return b.sequence>a.sequence?1:0;
  return x?0:y?1:-1;
}
struct SlotChoice { uint32_t slot;bool markTried; };
inline SlotChoice chooseSlot(const SlotRecord *newest) {
  if (!newest) return {0,false};  // straight after flashing over USB
  if (newest->confirmed!=kErased) return {newest->slot,false};
  if (newest->tried!=kErased) return {1-newest->slot,false};
  return {newest->slot,true};
}
// First two vectors: stack inside RAM, reset handler inside the same slot, Thumb.
inline bool slotBootable(uint32_t slot,uint32_t stack,uint32_t reset) {
  return stack>0x20000000 && stack<=0x20040000 && !(stack&3) && (reset&1) && reset>kSlotAddr[slot] && reset<kSlotAddr[slot]+kSlotSize;
}
