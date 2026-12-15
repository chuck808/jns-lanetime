#pragma once
#include "optics.hpp"
namespace jns {
class Beam {
 public:
  static constexpr uint64_t clearUs=20000, breakUs=200;
  Optics config;
  Readings stats;
  void configure(Optics v,bool broken,uint64_t now) {
    config=v; stats=Readings(); emitted_=true; event_=false;
    broken_=broken; changed_=now; tracking_=false;
    // Ignore queued edges from before the carrier change.
    configured_=now;
  }
  void edge(bool broken,uint64_t at) {
    if (at<configured_ || at<changed_) return;
    advance(at);
    if (broken==broken_) return;
    if (broken && config.on) { ++stats.raw; tracking_=true; }
    if (!broken && tracking_) {
      const uint64_t w=at-changed_;
      stats.last=w>UINT32_MAX?UINT32_MAX:uint32_t(w);
      if (!stats.shortest || stats.last<stats.shortest) stats.shortest=stats.last;
      if (!emitted_) ++stats.bad;
      tracking_=false;
    }
    broken_=broken; changed_=at; emitted_=false;
  }
  void advance(uint64_t now) {
    if (config.on && broken_ && !emitted_ && now>=changed_ && now-changed_>=config.us) {
      if (!event_) { event_=true; eventAt_=changed_; }
      ++stats.good; emitted_=true;
    }
  }
  bool clear(uint64_t now) const { return config.on && !broken_ && now>=changed_ && now-changed_>=clearUs; }
  bool take(uint64_t& at) {
    if (!event_) return false;
    at=eventAt_; event_=false; return true;
  }
 private:
  bool broken_=true, emitted_=true, event_=false, tracking_=false;
  uint64_t changed_=0, eventAt_=0, configured_=0;
};
}
