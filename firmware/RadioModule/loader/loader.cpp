// Started by the Adafruit bootloader instead of the program. Picks slot A or B.
// Uses no static RAM: the bootloader and the MBR keep data there.
#include <cstddef>
#include "../FlashMap.h"
static volatile uint32_t &reg(uint32_t address) { return *reinterpret_cast<volatile uint32_t*>(address); }
static const uint32_t kNvmcReady=0x4001E400,kNvmcConfig=0x4001E504,kGpregret=0x4000051C,kAircr=0xE000ED0C;
static void writeWord(uint32_t address,uint32_t value) {
  reg(kNvmcConfig)=1;while (!reg(kNvmcReady)) {}
  reg(address)=value;while (!reg(kNvmcReady)) {}
  reg(kNvmcConfig)=0;while (!reg(kNvmcReady)) {}
}
static uint32_t setVectorTable(uint32_t address) {  // sd_softdevice_vector_table_base_set
  register uint32_t r0 asm("r0")=address;
  asm volatile("svc 0x13":"+r"(r0)::"r1","r2","r3","r12","lr","memory","cc");
  return r0;
}
static bool bootable(uint32_t slot) { return slotBootable(slot,reg(kSlotAddr[slot]),reg(kSlotAddr[slot]+4)); }
extern "C" [[noreturn]] void loaderMain() {
  const SlotRecord *a=reinterpret_cast<const SlotRecord*>(kRecordAddr[0]),*b=reinterpret_cast<const SlotRecord*>(kRecordAddr[1]);
  const int newest=newestRecord(*a,*b);
  SlotChoice choice=chooseSlot(newest<0?nullptr:newest?b:a);
  if (!bootable(choice.slot)) choice={1-choice.slot,false};
  if (!bootable(choice.slot)) {  // nothing to start: wait for a program over USB
    reg(kGpregret)=0x57;reg(kAircr)=0x05FA0004;for (;;) {}
  }
  if (choice.markTried) writeWord(kRecordAddr[newest]+offsetof(SlotRecord,tried),0);
  const uint32_t base=kSlotAddr[choice.slot],stack=reg(base),entry=reg(base+4);
  setVectorTable(base);
  asm volatile("msr msp,%0\n isb\n bx %1"::"r"(stack),"r"(entry));
  for (;;) {}
}
extern "C" void fault() { reg(kAircr)=0x05FA0004;for (;;) {} }
__attribute__((section(".vectors"),used)) static const uintptr_t vectors[16]={
  0x20040000,reinterpret_cast<uintptr_t>(loaderMain),reinterpret_cast<uintptr_t>(fault),reinterpret_cast<uintptr_t>(fault),
  reinterpret_cast<uintptr_t>(fault),reinterpret_cast<uintptr_t>(fault),reinterpret_cast<uintptr_t>(fault)};
