// wwe2k14 - the Breaking Point probe's hooks and sampler (session 158): a log-only probe that
// names the submission decision from one normal phone match. Included once, from
// src/situation_director.h, next to the reversal probe. The constants, log lines and sampling
// rules are src/breakpoint_probe_core.h.
//
// Three hooks, all log-only, the original always called exactly once and its return untouched:
//   sub_825B3A00  the decision recorder (loser, kind, winner slot) - every call logged.
//   sub_82796C70  the tap-out script entry - announce and first-seen before any throttle, then
//                 detail on a changed armed pair / meter or once a second.
//   sub_82796540  the escape script entry - same shape.
// Plus a tick sampler (called from src/cheats_tick.h before its idle return, like the RT edge
// log): while any char plays a hold move (58000..58398) it logs the holder, the armed SREF
// pair and both chars' meter fields once a second, with a line when the hold starts and ends.
//
// No toggle and no cvar, like the reversal probe: this is a beta probe, not a cheat, and a
// panel switch would promise a guard that does not exist yet. Idle cost is the match-clock
// read outside a match and a 9-slot move scan inside one; the SREF tag walk only runs in the
// script hooks and while a hold is being sampled. Nothing is written to the game, no game
// function is called from the tick, and every pointer read out of guest memory is range-checked
// before it is dereferenced. The COM word is logged as read; it does not by itself prove a
// human seat (CPU Passive writes it to 0), so no guard is decided here.
#pragma once

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include <chrono>
#include <cstdint>
#include <cstring>
#include <vector>

#include "breakpoint_probe_core.h"
#include "guest_mem.h"  // scenario::U32/U8 (guest reads)

REX_EXTERN(__imp__sub_825B3A00);  // decision recorder: (loser char, kind, winner slot); kind 2 = submission
REX_EXTERN(__imp__sub_82796C70);  // tap-out script entry: (script arg) -> 0; gates on int([r29+0x414]) >= 100
REX_EXTERN(__imp__sub_82796540);  // escape script entry: (script arg) -> 0; gates on a char+0x414 reading of 60

namespace wwe2k14::breakpoint_probe {

// A guest address is readable only in guest RAM (the same guard the reversal probe uses);
// anything else reads as 0 and never touches the translator.
inline bool Plausible(uint32_t p) { return p >= 0x10000 && p < 0xC0000000u; }
inline uint32_t ReadU32(uint32_t a) { return Plausible(a) ? scenario::U32(a) : 0; }
inline uint8_t ReadU8(uint32_t a) { return Plausible(a) ? scenario::U8(a) : 0; }

inline uint64_t NowMs() {
  return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count());
}

// One char's running move id: the halfword at [[char+0x1C]] (the high half of the big-endian
// word there). 0 when the chain is unreadable. No variant field is read: none is proven for a
// running move, only the starter's r6 argument, which the reversal probe already logs.
inline uint32_t ReadMoveId(uint32_t ch) {
  const uint32_t record = ReadU32(ch + kMoveRecordOff);
  if (!Plausible(record)) return 0;
  return (ReadU32(record) >> 16) & 0xFFFFu;
}

inline CharSnap ReadChar(uint32_t ch, int table_slot) {
  CharSnap s;
  s.ch = ch;
  s.table_slot = table_slot;
  if (!Plausible(ch)) return s;
  s.readable = true;
  s.slot_word = ReadU32(ch + kSlotOff);
  s.role = ReadU32(ch + kRoleOff);
  const uint32_t com = ReadU32(ch + kComOff);
  s.com_ok = Plausible(com);
  s.com = s.com_ok ? ReadU32(com + kComWordOff) : 0;
  s.move = ReadMoveId(ch);
  s.meter_bits = ReadU32(ch + kMeterOff);
  s.meter_pair_bits = ReadU32(ch + kMeterPairOff);
  for (int i = 0; i < 3; ++i) s.decision[i] = ReadU8(ch + kDecisionOff + uint32_t(i));
  return s;
}

// The component node tagged `tag` in the list headed at `head`, or 0. This mirrors the game's
// own lookup (sub_82C31CB0, the walk src/mouse_back.h already copies): the child chain (+20,
// at most 255 links) comparing [node+4], then the head itself and its sibling chain (+16).
// Host-side reads only, every node range-checked, so the tick never calls into the game.
inline uint32_t FindComponent(uint32_t head, uint32_t tag) {
  if (!Plausible(head)) return 0;
  uint32_t node = head;
  for (int i = 0; i < 255; ++i) {
    node = ReadU32(node + 20);
    if (!Plausible(node)) break;
    if (ReadU32(node + 4) == tag) return node;
  }
  uint32_t sibling = head;
  for (int i = 0; i < 255 && Plausible(sibling); ++i) {
    if (ReadU32(sibling + 4) == tag) return sibling;
    sibling = ReadU32(sibling + 16);
  }
  return 0;
}

inline SrefSnap ReadSref(uint32_t ch, int table_slot) {
  SrefSnap s;
  s.owner = ch;
  s.owner_slot = table_slot;
  if (!Plausible(ch)) return s;
  s.node = FindComponent(ch + kSrefListOff, kSrefTag);
  if (!Plausible(s.node)) return s;
  s.data = ReadU32(s.node + kCompDataOff);
  if (!Plausible(s.data)) return s;
  s.found = true;
  s.winner = ReadU32(s.data + kSrefWinnerOff);
  s.loser = ReadU32(s.data + kSrefLoserOff);
  s.float_a_bits = ReadU32(s.data + kSrefFloatAOff);
  s.float_b_bits = ReadU32(s.data + kSrefFloatBOff);
  return s;
}

inline FinishSnap ReadFinish() {
  FinishSnap s;
  s.finish = ReadU32(kFinishWord);
  s.winner_byte = ReadU8(kFinishWinner);
  s.loser_byte = ReadU8(kFinishLoser);
  s.judge = ReadU32(kJudgePtr);
  s.judge_ok = Plausible(s.judge);
  if (s.judge_ok) {
    s.judge_words[0] = ReadU32(s.judge + 72);
    s.judge_words[1] = ReadU32(s.judge + 80);
    s.judge_words[2] = ReadU32(s.judge + 92);
  }
  return s;
}

// The slot table as the probe sees it: every occupied slot's char, plus each char's SREF.
struct Scan {
  std::vector<CharSnap> chars;
  std::vector<SrefSnap> srefs;
  int ArmedCount() const {
    int n = 0;
    for (const SrefSnap& s : srefs) n += s.Armed() ? 1 : 0;
    return n;
  }
  const CharSnap* Find(uint32_t ch) const {
    for (const CharSnap& s : chars)
      if (s.ch == ch) return &s;
    return nullptr;
  }
};

inline Scan ScanSlots(bool with_sref) {
  Scan scan;
  for (int slot = 0; slot < kSlots; ++slot) {
    const uint32_t ch = ReadU32(kCharTable + 4u * uint32_t(slot));
    if (!Plausible(ch)) continue;
    scan.chars.push_back(ReadChar(ch, slot));
    if (with_sref) scan.srefs.push_back(ReadSref(ch, slot));
  }
  return scan;
}

// Log the chars that matter for one event: a hold player, an armed SREF's owner, and the
// winner/loser it names (snapped on the spot when they are not in the slot table). Each char
// once, then each armed SREF, then the finish globals.
inline void LogRelevant(const Scan& scan) {
  std::vector<uint32_t> logged;
  auto log_char = [&](uint32_t ch) {
    if (!ch) return;
    for (uint32_t seen : logged)
      if (seen == ch) return;
    logged.push_back(ch);
    if (const CharSnap* s = scan.Find(ch)) {
      REXLOG_INFO("[wwe2k14][breakpoint-probe] {}", CharText("char", *s));
    } else {
      REXLOG_INFO("[wwe2k14][breakpoint-probe] {}", CharText("char", ReadChar(ch, -1)));
    }
  };
  for (const CharSnap& s : scan.chars)
    if (IsHoldMove(s.move)) log_char(s.ch);
  for (const SrefSnap& s : scan.srefs) {
    if (!s.Armed()) continue;
    log_char(s.owner);
    log_char(s.winner);
    log_char(s.loser);
    REXLOG_INFO("[wwe2k14][breakpoint-probe] {}", SrefText(s));
  }
  REXLOG_INFO("[wwe2k14][breakpoint-probe] {}", FinishText(ReadFinish()));
}

// A cheap signature of the armed state: the pair, the owner, and each named char's meter as an
// integer, so a meter crossing a whole percent re-logs inside the throttle window.
inline uint64_t Signature(const Scan& scan) {
  uint64_t sig = 1469598103934665603ull;
  auto mix = [&](uint64_t v) { sig = (sig ^ v) * 1099511628211ull; };
  for (const CharSnap& s : scan.chars)
    if (IsHoldMove(s.move)) mix(s.ch), mix(s.move);
  for (const SrefSnap& s : scan.srefs) {
    if (!s.Armed()) continue;
    mix(s.owner);
    mix(s.winner);
    mix(s.loser);
    for (uint32_t ch : {s.owner, s.winner, s.loser}) {
      const CharSnap snap = scan.Find(ch) ? *scan.Find(ch) : ReadChar(ch, -1);
      float meter;
      const uint32_t bits = snap.meter_bits;
      std::memcpy(&meter, &bits, sizeof meter);
      mix(uint64_t(int64_t(meter)));
    }
  }
  return sig;
}

// Announce once per hook (and once for the sampler), before any filter or throttle: a missing
// announce in the log means that point never ran, not that it was filtered out.
struct Announce {
  bool recorder = false;
  bool tap_out = false;
  bool escape = false;
  bool sampler = false;
};
inline Announce& Announced() {
  static Announce announce;
  return announce;
}

inline void OnRecorder(PPCContext& ctx, uint8_t* base) {
  const uint32_t lr = uint32_t(ctx.lr);
  const uint32_t loser = uint32_t(ctx.r3.u64), kind = uint32_t(ctx.r4.u64), winner_slot = uint32_t(ctx.r5.u64);
  if (!Announced().recorder) {
    Announced().recorder = true;
    REXLOG_INFO("[wwe2k14][breakpoint-probe] recorder hook alive (sub_825B3A00, log-only)");
  }
  const bool first = NoteRecorderSite(lr, kind);
  const CharSnap loser_before = ReadChar(loser, -1);
  const uint32_t winner = winner_slot < uint32_t(kSlots) ? ReadU32(kCharTable + 4u * winner_slot) : 0;
  const CharSnap winner_before = ReadChar(winner, winner ? int(winner_slot) : -1);
  __imp__sub_825B3A00(ctx, base);  // the original always runs, exactly once; nothing is flipped
  const CharSnap loser_after = ReadChar(loser, -1);
  REXLOG_INFO("[wwe2k14][breakpoint-probe] {}",
              RecorderText(lr, loser, kind, winner_slot, ReadU32(kMatchClock), first, loser_before.decision,
                           loser_after.decision));
  REXLOG_INFO("[wwe2k14][breakpoint-probe] {}", CharText("loser", loser_before));
  REXLOG_INFO("[wwe2k14][breakpoint-probe] {}", CharText("winner", winner_before));
  REXLOG_INFO("[wwe2k14][breakpoint-probe] {}", FinishText(ReadFinish()));
}

inline void OnScript(PPCContext& ctx, uint8_t* base, const char* name, uint32_t fn,
                     void (*original)(PPCContext&, uint8_t*), bool& announced, ScriptThrottle& throttle) {
  const uint32_t lr = uint32_t(ctx.lr);
  const uint32_t arg = uint32_t(ctx.r3.u64);
  if (!announced) {
    announced = true;
    REXLOG_INFO("[wwe2k14][breakpoint-probe] {} hook alive ({}, log-only)", name, Hex(fn));
  }
  const bool first = NoteScriptSite(fn, lr);
  // The armed scan runs before the original (the decision clears the loser) and names the
  // chars the script itself resolved through its slot lookup, which the hook cannot see.
  const Scan before = ScanSlots(true);
  const bool log = throttle.ShouldLog(Signature(before), NowMs(), first);
  original(ctx, base);  // the original always runs, exactly once; its return is left as it is
  if (!log) return;
  const int armed_after = ScanSlots(true).ArmedCount();
  REXLOG_INFO("[wwe2k14][breakpoint-probe] {}",
              ScriptText(name, fn, lr, arg, uint32_t(ctx.r3.u64), ReadU32(kMatchClock), first, before.ArmedCount(),
                         armed_after));
  LogRelevant(before);
}

inline void OnTapOut(PPCContext& ctx, uint8_t* base) {
  static ScriptThrottle throttle;
  OnScript(ctx, base, "tap-out", kTapOutFn, __imp__sub_82796C70, Announced().tap_out, throttle);
}

inline void OnEscape(PPCContext& ctx, uint8_t* base) {
  static ScriptThrottle throttle;
  OnScript(ctx, base, "escape", kEscapeFn, __imp__sub_82796540, Announced().escape, throttle);
}

// The tick sampler. Called once a frame from the cheats tick, before its idle return, so the
// probe runs with every cheat off. Outside a match it is one clock read; inside one, the slot
// scan reads running move ids only, and the full scan (SREF walks included) runs just for the
// start / sample / end lines. No game function is called and nothing is written.
inline void TickSample(PPCContext&, uint8_t*) {
  static HoldSampler sampler;
  const uint32_t clock = ReadU32(kMatchClock);
  if (clock == 0) {
    if (sampler.Update(false, 0, NowMs()) == HoldSampler::Event::kEnded)
      REXLOG_INFO("[wwe2k14][breakpoint-probe] {}", HoldEventText("ended (match clock reset)", clock));
    return;
  }
  if (!Announced().sampler) {
    Announced().sampler = true;
    REXLOG_INFO("[wwe2k14][breakpoint-probe] sampler alive (hold moves 58000..58398, 1 sample/s, log-only)");
  }
  uint32_t holder = 0;
  for (int slot = 0; slot < kSlots && !holder; ++slot) {
    const uint32_t ch = ReadU32(kCharTable + 4u * uint32_t(slot));
    if (Plausible(ch) && IsHoldMove(ReadMoveId(ch))) holder = ch;
  }
  const HoldSampler::Event event = sampler.Update(holder != 0, holder, NowMs());
  if (event == HoldSampler::Event::kNone) return;
  if (event == HoldSampler::Event::kStarted)
    REXLOG_INFO("[wwe2k14][breakpoint-probe] {}", HoldEventText("started", clock));
  if (event == HoldSampler::Event::kEnded)
    REXLOG_INFO("[wwe2k14][breakpoint-probe] {}", HoldEventText("ended", clock));
  LogRelevant(ScanSlots(true));
}

}  // namespace wwe2k14::breakpoint_probe

// ORIGINAL-IN: the probe's hooks. Each calls the original exactly once and only reads and logs;
// no return is flipped and no guest state is written.
REX_HOOK_RAW(sub_825B3A00) { wwe2k14::breakpoint_probe::OnRecorder(ctx, base); }
REX_HOOK_RAW(sub_82796C70) { wwe2k14::breakpoint_probe::OnTapOut(ctx, base); }
REX_HOOK_RAW(sub_82796540) { wwe2k14::breakpoint_probe::OnEscape(ctx, base); }
