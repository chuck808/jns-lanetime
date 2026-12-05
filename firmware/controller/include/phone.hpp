#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "controller.hpp"

namespace jns {
enum class PhoneAction : uint8_t { None, Arm, Cancel };

struct PhoneState {
  uint32_t boot=0, attempt=0;
  uint16_t metres=10;
  uint8_t lanes=1;
  bool flying=true, startClear=false, canArm=false, canCancel=false;
  State state=State::Idle;
  uint32_t ms=0;
  const char* finish="No status";  // Static status label.
  char reason[80]={};
};

// Hotspot key: 8 characters (WPA2's minimum) from an alphabet without look-alikes
// (no 0/o, 1/l/i), so it can still be typed when the QR code cannot be scanned.
constexpr char kKeyAlphabet[]="abcdefghjkmnpqrstuvwxyz23456789";
constexpr uint8_t kKeyLength=8;
inline bool phoneKeyValid(const char* key) {
  if (strlen(key)!=kKeyLength) return false;
  for (const char* c=key;*c;++c) if (!strchr(kKeyAlphabet,*c)) return false;
  return true;
}
template <typename Random> void makePhoneKey(char (&out)[16],Random random) {
  for (uint8_t i=0;i<kKeyLength;++i) out[i]=kKeyAlphabet[random()%(sizeof(kKeyAlphabet)-1)];
  out[kKeyLength]=0;
}
// The text of a "join this Wi-Fi" QR code, which phone cameras offer to join directly.
// Name and key come from phoneKeyValid()'s alphabet and "LaneTime-XXXXXX", so they need
// no escaping; anything else is refused rather than escaped.
inline bool wifiQrText(const char* name,const char* key,char* out,size_t size) {
  for (const char* c=name;*c;++c) if (strchr("\\;,:\"",*c)) return false;
  if (!phoneKeyValid(key)) return false;
  const int n=snprintf(out,size,"WIFI:T:WPA;S:%s;P:%s;;",name,key);
  return n>0 && size_t(n)<size;
}

// A command refers to the particular setup/attempt visible on the phone. A
// delayed ARM cannot become a second run; a CANCEL cannot retire its successor.
struct PhoneRequest {
  PhoneAction action=PhoneAction::None;
  uint32_t boot=0, attempt=0;
  uint16_t metres=0;
  uint64_t received=0;
  bool applies(const PhoneState& s,uint64_t now) const {
    if (now<received || now-received>1500000 || boot!=s.boot ||
        attempt!=s.attempt || metres!=s.metres || !s.flying || s.lanes!=1) return false;
    return (action==PhoneAction::Arm && s.canArm) || (action==PhoneAction::Cancel && s.canCancel);
  }
};
}
