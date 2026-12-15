#pragma once
#include <stdint.h>
#include <string.h>
#include <lanetime/beam.hpp>
#include <lanetime/protocol.hpp>
#include <lanetime/timebase.hpp>
namespace jns {
enum class FinishState { Idle, Armed, Cued, Running, Complete, Stopped, Invalid };
// Provisional: quiet gap that ends one rider's burst of breaks. Measure on real bikes.
constexpr uint64_t kBurstUs=500000;
// Lane one accepts START from ST-1; lanes 2–4 bind their matching external start post.
// Single-owner logic; interrupt/radio callbacks must queue events to its owner.
class FinishSensor {
 public:
  FinishSensor(uint32_t system,uint32_t boot,uint8_t lane=1):system_(system),boot_(boot),lane_(lane) {
    if (lane<1 || lane>4) hardwareFault("lane outside 1-4");
  }
  FinishState state() const { return state_; }
  uint64_t elapsed() const { return elapsed_; }
  Beam& optics() { return beam_; }
  bool canTune(const uint8_t* mac,const Maintenance& m) const {
    return bound_ && online_ && !locked_ && !adopted() && lane_==1 &&
      !memcmp(controller_,mac,6) && m.session==session_ && m.boot==boot_;
  }
  bool clear(uint64_t now) const { return beam_.clear(now); }
  bool ready(uint64_t now) const { return !locked_ && online_ && clock_.ready(now) && clear(now) && startReady(now); }
  // Latched fault: only a restart recovers.
  bool faulted() const { return locked_; }
  // Why the first fault latched, for the serial log.
  const char* faultReason() const { return why_; }
  void hardwareFault(const char* why="hardware") { if (!locked_) why_=why; locked_=true; invalidate(); }
  // Lost edges/control messages cannot be reconstructed.
  void overflow(const char* why="events lost") { hardwareFault(why); }
  void edge(bool broken,uint64_t at) {
    beam_.edge(broken,at); takeBreak();
  }
  void tick(uint64_t now) {
    beam_.advance(now); takeBreak();
    if (locked_) return;
    if (online_ && now>=lastStatus_ && now-lastStatus_>3000000) {
      online_=false; clock_=Timebase(); invalidate();
    }
    if (!adopted()) return;
    if (!clock_.ready(now) || (lane_>1 && !startFresh(now))) { invalidate(); return; }
    if (!sealed_ && state_!=FinishState::Complete && (anonymous_ ? (haveStart_ && now>=receivedStart_ && now-receivedStart_>30000000) : now-armLocal_>30000000)) { invalidate(); return; }
    if (sealed_ || !haveStart_ || state_==FinishState::Complete) return;
    uint64_t remoteNow=0; clock_.toRemote(now,remoteNow);
    if (mode_==Mode::Standing && remoteNow<startRemote_) return;
    state_=FinishState::Running;
    while (count_ && clock_.interpolable(breaks_[0])) {
      uint64_t finishRemote=0; clock_.toRemote(breaks_[0],finishRemote);
      for (uint8_t i=1;i<count_;++i) breaks_[i-1]=breaks_[i];
      --count_;
      if (finishRemote<=startRemote_) continue; // Stray break before start.
      const uint64_t elapsed=finishRemote-startRemote_;
      if (elapsed>30000000) { invalidate(); return; }
      elapsed_=elapsed; state_=FinishState::Complete; count_=0; return;
    }
  }
  // p has already passed shared decode(). at is the receive callback timestamp.
  void receive(const uint8_t* mac,const Packet& p,uint64_t at) {
    if (locked_ || p.system!=system_ || !p.boot) return;
    // A second finish post claiming this lane cannot safely share the set.
    if (p.role==Role::Finish && p.lane==lane_ && p.kind==Kind::Status) { hardwareFault("another finish post has this lane"); return; }
    if (lane_>1 && p.role==Role::Start && p.lane==lane_) {
      externalStart(mac,p,at); return;
    }
    if (p.role!=Role::Controller || p.lane!=1 || !p.session) return;
    if (!bound_) {
      if (p.kind!=Kind::Status) return;
      memcpy(controller_,mac,6); bound_=true;
    } else if (memcmp(controller_,mac,6)) {
      if (p.kind==Kind::Status) hardwareFault("a second ST-1 is on air");
      return;
    }
    if (session_!=p.session) {
      if (p.kind!=Kind::Status) return;
      for (uint8_t i=0;i<retiredCount_;++i) if (retiredSessions_[i]==p.session) return;
      if (session_) {
        if (retiredCount_==8) { hardwareFault("ST-1 restarted too often"); return; }
        retiredSessions_[retiredCount_++]=session_;
      }
      startKnown_=false;
      session_=p.session; controllerBoot_=p.boot; clock_=Timebase(); online_=false; lastRemote_=0;
      // Retire the attempt already in progress at discovery/reboot; never resume it.
      attempt_=p.attempt; mode_=p.mode; mask_=p.mask; resetAttempt(); state_=FinishState::Idle;
    }
    if (p.boot!=controllerBoot_) { hardwareFault("ST-1 boot changed mid-session"); return; }
    if (p.kind==Kind::Status) {
      if (!p.value || p.value<=lastRemote_) return;
      if (online_ && at>=lastStatus_ && at-lastStatus_>3000000) { clock_=Timebase(); invalidate(); }
      lastRemote_=p.value; lastStatus_=at; online_=true; clock_.sample(session_,at,p.value);
      if (p.attempt<attempt_) return;
      if (p.flags&jns::Retired) {
        attempt_=p.attempt; invalidate(); state_=FinishState::Idle;
        mode_=p.mode; mask_=p.mask; return;
      }
      if ((p.flags&jns::Fault) && p.attempt>=attempt_) { attempt_=p.attempt; invalidate(); return; }
      if (adopted() && (p.attempt>attempt_ || p.mode!=mode_ || p.mask!=mask_)) invalidate();
      if (!adopted()) {
        mode_=p.mode; mask_=p.mask;
        if (!(p.flags&(jns::Armed|jns::Running|jns::Complete|jns::Fault))) state_=FinishState::Idle;
      }
      return;
    }
    if (!online_ || p.attempt<attempt_) return;
    if (p.kind==Kind::Cancel) { attempt_=p.attempt; invalidate(); state_=FinishState::Idle; return; }
    if (p.kind==Kind::Arm) {
      if (!p.attempt || p.attempt<=attempt_) return;
      // Consume this attempt even if not ready; duplicates cannot reopen a rejected arm.
      attempt_=p.attempt; mode_=p.mode; mask_=p.mask; resetAttempt();
      if (!(mask_&laneBit()) || !ready(at)) { invalidate(); return; }
      anonymous_=p.value==freeArm && lane_==1 && mask_==1 && mode_==Mode::Flying;
      armLocal_=at; clock_.toRemote(at,armRemote_); state_=FinishState::Armed; return;
    }
    if (p.attempt!=attempt_ || p.mode!=mode_ || p.mask!=mask_ || !adopted()) return;
    if (p.kind==Kind::Reveal) {
      if (sealed_) return;
      sealed_=true; count_=0;
      // Preserve Armed acknowledgement through ST-1's reveal lead-in without inventing a Result.
      if (state_!=FinishState::Complete) state_=FinishState::Stopped;
      if (!(p.finishedMask&laneBit())) elapsed_=0;
      return;
    }
    if (sealed_ || state_==FinishState::Complete) return;
    if ((lane_==1 && mode_==Mode::Flying && p.kind==Kind::Start) ||
        (mode_==Mode::Standing && p.kind==Kind::Go)) acceptStart(p,at);
  }

  Packet status(uint64_t now) const {
    Packet p; p.role=Role::Finish; p.lane=lane_; p.system=system_; p.boot=boot_; p.session=session_;
    p.attempt=attempt_; p.mode=mode_; p.mask=mask_;
    if (ready(now)) p.flags|=jns::Ready;
    if (adopted()) p.flags|=jns::Armed;
    if (haveStart_) p.flags|=jns::Running;
    if (state_==FinishState::Cued) p.flags&=~jns::Running;
    if (state_==FinishState::Complete) p.flags|=jns::Complete;
    if (locked_ || state_==FinishState::Invalid) p.flags|=jns::Fault;
    // Recoverable invalid attempts advertise Ready for a fresh ARM only after CANCEL/idle status.
    if (p.flags&jns::Fault) p.flags&=~jns::Ready;
    if (haveStart_ && mode_==Mode::Standing) { p.flags|=jns::Cued; p.value=startRemote_; }
    return p;
  }
  bool result(uint64_t now,Packet& p) const {
    if (state_!=FinishState::Complete || !elapsed_ || !online_ || !clock_.ready(now)) return false;
    p=status(now); p.kind=Kind::Result; p.value=elapsed_; return true;
  }
 private:
  uint8_t laneBit() const { return uint8_t(1U<<(lane_-1)); }
  bool startFresh(uint64_t now) const {
    return startKnown_ && (now<=startSeen_ || now-startSeen_<=3000000);
  }
  bool startReady(uint64_t now) const {
    return lane_==1 || (startFresh(now) && startStatus_.session==session_ &&
      startStatus_.mode==mode_ && startStatus_.mask==mask_ &&
      (startStatus_.flags&jns::Ready) && !(startStatus_.flags&jns::Fault));
  }
  void externalStart(const uint8_t* mac,const Packet& p,uint64_t at) {
    if (!session_ || p.session!=session_ || !online_) return;
    if (p.kind==Kind::Status) {
      // A fresh second identity is a conflict, not a replacement post.
      if (startKnown_ && memcmp(startMac_,mac,6) && (adopted() || startFresh(at))) {
        hardwareFault("two start posts for this lane"); return;
      }
      if (adopted() && startKnown_ && p.boot!=startStatus_.boot) { invalidate(); return; }
      if (adopted() && p.attempt<attempt_) return; // Delayed status cannot refresh the peer.
      if (adopted() && (p.attempt!=attempt_ || p.mode!=mode_ || p.mask!=mask_ || (p.flags&jns::Fault))) {
        invalidate(); return;
      }
      memcpy(startMac_,mac,6); startStatus_=p; startSeen_=at; startKnown_=true;
      return;
    }
    if (p.kind!=Kind::Start || mode_!=Mode::Flying || !adopted() || sealed_ ||
        !startFresh(at) || memcmp(startMac_,mac,6) || p.boot!=startStatus_.boot ||
        p.attempt!=attempt_ || p.mode!=mode_ || p.mask!=mask_ ||
        startStatus_.attempt!=attempt_ || !(startStatus_.flags&jns::Armed) ||
        (startStatus_.flags&jns::Fault)) return;
    acceptStart(p,at);
  }
  void acceptStart(const Packet& p,uint64_t at) {
    if (haveStart_ || sealed_ || state_==FinishState::Complete) return;
    uint64_t remoteNow=0;
    if (!clock_.ready(at) || !clock_.toRemote(at,remoteNow) || p.value<armRemote_ ||
        !p.value || (!anonymous_ && at-armLocal_>30000000)) { invalidate(); return; }
    if (mode_==Mode::Standing && (p.value<=remoteNow || p.value-remoteNow>5000000)) { invalidate(); return; }
    // Provisional 10 ms allowance for one-way timebase bias, not an accuracy claim.
    if (mode_==Mode::Flying && p.value>remoteNow && p.value-remoteNow>10000) { invalidate(); return; }
    receivedStart_=at; haveStart_=true; startRemote_=p.value;
    state_=mode_==Mode::Standing?FinishState::Cued:FinishState::Running;
  }
  bool adopted() const { return state_==FinishState::Armed || state_==FinishState::Cued ||
      state_==FinishState::Running || state_==FinishState::Complete || state_==FinishState::Stopped; }
  void resetAttempt() { haveStart_=sealed_=seenBreak_=false; count_=0; elapsed_=startRemote_=lastBreak_=0; }
  void invalidate() { resetAttempt(); state_=FinishState::Invalid; }
  void takeBreak() {
    uint64_t at=0; if (!beam_.take(at) || !adopted() || sealed_ || state_==FinishState::Complete || at<armLocal_) return;
    // A hub-height beam sees tyre, spokes, hub, fork, frame, legs and rear wheel as separate
    // breaks. Only the first break of a burst is a candidate; the burst ends after a quiet gap.
    const bool burst=seenBreak_ && at-lastBreak_<kBurstUs;
    lastBreak_=at; seenBreak_=true;
    if (burst) return;
    if (count_==8) { invalidate(); return; }
    breaks_[count_++]=at;
  }
  uint32_t system_,boot_,controllerBoot_=0,attempt_=0;
  Packet startStatus_;
  uint8_t lane_,startMac_[6]={},controller_[6]={},mask_=1,count_=0,retiredCount_=0;
  uint64_t session_=0,retiredSessions_[8]={},lastStatus_=0,lastRemote_=0,armLocal_=0,armRemote_=0,
      startRemote_=0,elapsed_=0,startSeen_=0,lastBreak_=0,breaks_[8]={};
  const char* why_="";
  bool startKnown_=false,bound_=false,online_=false,locked_=false,haveStart_=false,sealed_=false,seenBreak_=false;
  Mode mode_=Mode::Flying;
  FinishState state_=FinishState::Idle;
  Timebase clock_;
  bool anonymous_=false;
  uint64_t receivedStart_=0;
  Beam beam_;
};
}
