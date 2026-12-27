#include <cassert>
#include <cstdio>
#include "UpdateHeader.h"
int main() {
  SignedUpdateHeader h{},out{};
  std::memcpy(h.header.magic,"C6UP",4);h.header.format=1;h.header.device=UpdateDevice::Keypad;h.header.size=800000;
  const auto bytes=reinterpret_cast<const uint8_t*>(&h);
  const auto check=[&](size_t n=sizeof(h)) { return checkUpdateHeader(bytes,n,UpdateDevice::Keypad,0x1E0000,out); };
  assert(check()==UpdateCode::Ready && out.header.size==800000);
  assert(check(sizeof(h)-1)==UpdateCode::BadHeader && check(sizeof(h)+1)==UpdateCode::BadHeader);
  h.header.device=UpdateDevice::RadioModule;assert(check()==UpdateCode::WrongDevice);h.header.device=UpdateDevice::Keypad;
  h.header.size=0x1E0001;assert(check()==UpdateCode::BadSize);h.header.size=0;assert(check()==UpdateCode::BadSize);h.header.size=800000;
  h.header.version[15]='x';assert(check()==UpdateCode::BadHeader);h.header.version[15]=0;
  h.header.magic[0]='X';assert(check()==UpdateCode::BadHeader);
  h.header.magic[0]='C';h.header.slot=1;assert(check()==UpdateCode::WrongSlot);  // the keypad has no slots
  h.header.device=UpdateDevice::RadioModule;
  assert(checkUpdateHeader(bytes,sizeof(h),UpdateDevice::RadioModule,0x61000,out,1)==UpdateCode::BadSize);h.header.size=300000;
  assert(checkUpdateHeader(bytes,sizeof(h),UpdateDevice::RadioModule,0x61000,out,1)==UpdateCode::Ready);
  assert(checkUpdateHeader(bytes,sizeof(h),UpdateDevice::RadioModule,0x61000,out,2)==UpdateCode::WrongSlot);
  const uint8_t data[]={0x00,0x01,0,0,9,8,7};
  const uint8_t *payload=nullptr;size_t count=0;
  assert(updateChunk(data,7,256,1000,payload,count) && count==3 && payload[0]==9);
  assert(!updateChunk(data,7,255,1000,payload,count));  // gap or repeat
  assert(!updateChunk(data,7,256,258,payload,count));   // past the end
  assert(!updateChunk(data,4,256,1000,payload,count) && !updateChunk(nullptr,9,0,1000,payload,count));
  std::puts("PASS: update header limits, target device and ordered chunks");
}
