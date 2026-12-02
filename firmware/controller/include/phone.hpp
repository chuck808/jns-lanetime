#pragma once
#include <stdint.h>
#include <string.h>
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
