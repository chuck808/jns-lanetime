#pragma once
#include <string.h>
#include "protocol.hpp"

namespace jns {
// Independent maintenance frames. Same queue slot size, distinct signature.
// No LN-1 changes. One-lane Free-ride uses Flying plus an ARM marker.
constexpr uint64_t freeArm=0x46524545ULL;
struct Optics {
  uint8_t pwm=8;
  uint16_t us=200;
  bool on=true;
  bool valid() const { return pwm>=1 && pwm<=128 && us>=100 && us<=5000; }
  uint32_t settings() const { return uint32_t(us)*256+pwm; }
  void restore(uint32_t n) {
    if ((n>>8)>5000) return;
    Optics v; v.pwm=uint8_t(n); v.us=n>>8;
    if (v.valid()) *this=v;
  }
};
struct Readings {
  uint32_t raw=0,good=0,bad=0,last=0,shortest=0;
};
struct Maintenance {
  uint64_t session=0;
  uint32_t boot=0, seq=0;
  Optics config;
  Readings stats;
  bool clear=false, failed=false;
  uint8_t command=0; // 0 report, 1 apply, 2 save, 3 clear counters
  void write(uint8_t* b,uint32_t system) const {
    memcpy(b,"IR01",4); put(b+4,system,4); put(b+8,session,8);
    put(b+16,boot,4); put(b+20,seq,4);
    b[24]=command|(config.on?4:0)|(clear?8:0)|(failed?16:0);
    b[25]=config.pwm; put(b+26,config.us,2);
    put(b+28,stats.raw,3); put(b+31,stats.good,3); put(b+34,stats.bad,3);
    put(b+37,stats.last>65535?65535:stats.last,2);
    put(b+39,stats.shortest>65535?65535:stats.shortest,2);
  }
  bool read(const uint8_t* b,uint32_t system) {
    if (memcmp(b,"IR01",4) || get(b+4,4)!=system || b[24]>31) return false;
    session=get(b+8,8); boot=get(b+16,4); seq=get(b+20,4);
    command=b[24]&3; config.on=b[24]&4; clear=b[24]&8; failed=b[24]&16;
    config.pwm=b[25]; config.us=get(b+26,2);
    stats.raw=get(b+28,3); stats.good=get(b+31,3); stats.bad=get(b+34,3);
    stats.last=get(b+37,2); stats.shortest=get(b+39,2);
    return boot && session && config.valid();
  }
};
static_assert(kPacketSize==41,"review IR telemetry layout");
}
