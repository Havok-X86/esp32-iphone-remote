#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
// Signed description sent before the image. Must match update_ble.py.
enum class UpdateDevice : uint8_t { Keypad=1, RadioModule=2 };
struct __attribute__((packed)) UpdateHeader {
  char magic[4];        // "C6UP"
  uint8_t format;       // 1
  UpdateDevice device;
  uint16_t slot;        // keypad: 0; radio module: 1 = A, 2 = B (linked for that address)
  uint32_t size;
  uint8_t sha256[32];
  char version[16];     // NUL padded
};
struct __attribute__((packed)) SignedUpdateHeader {
  UpdateHeader header;
  uint8_t signature[64];  // ECDSA P-256 r||s over SHA-256(header)
};
static_assert(sizeof(UpdateHeader)==60 && sizeof(SignedUpdateHeader)==124,"Shared with update_ble.py");

enum class UpdateCode : uint8_t { Ready=1, Progress=2, Done=3,
  BadHeader=0x80, BadSignature=0x81, WrongDevice=0x82, BadSize=0x83, FlashError=0x84,
  LostData=0x85, HashMismatch=0x86, Timeout=0x87, WrongSlot=0x88 };

// Everything except the signature. Returns Ready when acceptable.
inline UpdateCode checkUpdateHeader(const uint8_t *data,size_t length,UpdateDevice device,size_t capacity,SignedUpdateHeader &out,uint16_t slot=0) {
  if (!data || length!=sizeof(SignedUpdateHeader)) return UpdateCode::BadHeader;
  std::memcpy(&out,data,sizeof(out));
  const UpdateHeader &h=out.header;
  if (std::memcmp(h.magic,"C6UP",4)!=0 || h.format!=1 || h.version[15]!='\0') return UpdateCode::BadHeader;
  if (h.device!=device) return UpdateCode::WrongDevice;
  if (h.slot!=slot) return UpdateCode::WrongSlot;
  if (h.size<1024 || h.size>capacity) return UpdateCode::BadSize;
  return UpdateCode::Ready;
}
// Data packet: little-endian offset + payload. Accepts only the next expected bytes.
inline bool updateChunk(const uint8_t *data,size_t length,uint32_t expected,uint32_t size,const uint8_t *&payload,size_t &count) {
  if (!data || length<=4) return false;
  const uint32_t offset=uint32_t(data[0])|uint32_t(data[1])<<8|uint32_t(data[2])<<16|uint32_t(data[3])<<24;
  count=length-4;payload=data+4;
  return offset==expected && expected<=size && count<=size-expected;
}
