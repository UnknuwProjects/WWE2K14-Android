// wwe2k14 - the Breaking Point probe's core (session 158): the constants, the log lines and the
// sampling rules for a log-only probe that names the submission decision from one normal phone
// match. Pure: no SDK, no game. Host-tested by tools/breakpoint/breakpoint_probe_test.cpp.
// The hooks and the tick sampler are src/breakpoint_probe.h; the one includer is
// src/situation_director.h.
//
// What the offline dissection proved (flat = PE - 0x4E00 for .text; data addresses are the same
// in both mappings):
//   RECORDER   sub_825B3A00 (PE 0x825B8800, INTERIOR, 27 direct bl callers) records a decision:
//              r3 = the losing char, r4 = the kind, r5 = the winner's slot. It writes the kind
//              to loser+1021 and the winner slot to loser+1022. Kind 2 maps to finish 6
//              (submission) in the finish table at 0x8201EB58.
//   TAP-OUT    sub_82796C70 (PE 0x8279BA70, gap after the previous function's blr, no direct
//              caller: script dispatch) reads the SREF component of a slot char (r29), takes
//              winner = [data+0x24] and loser = [data+0x28], and only records kind 2 (or 8 in
//              one mode) when int([r29+0x414]) >= 100. Which char r29 is - winner, loser or a
//              third char - is not proven offline; that is the probe's main question.
//   ESCAPE     sub_82796540 (PE 0x8279B340, INTERIOR, no direct caller) is the matching script
//              path: it gates on a char+0x414 reading of 60 and starts escape moves 2021..2028.
//   HOLD       a char plays a submission hold while its running move id ([[char+0x1C]] as a
//              halfword) is in 58000..58398. char+0x414 / char+0x418 are the float pair both
//              gates read; whether the value rises during the hold, and on which char, is the
//              other open question.
// Nothing here decides a guard: the COM word is logged as read (0 = human-driven, nonzero =
// CPU-driven), but CPU Passive also writes that word to 0, so a future cheat cannot classify
// a human seat from this word alone. The probe only records it, with slot and role beside it.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <set>
#include <string>
#include <utility>

namespace wwe2k14::breakpoint_probe {

// The three hooked entries, flat (codegen) addresses. The manifest lists all three: none of
// them is a .pdata start, so codegen would not emit a thunk for the hook otherwise.
inline constexpr uint32_t kRecorderFn = 0x825B3A00u;  // PE 0x825B8800, INTERIOR, 27 bl callers
inline constexpr uint32_t kTapOutFn = 0x82796C70u;    // PE 0x8279BA70, gap, 0 direct callers
inline constexpr uint32_t kEscapeFn = 0x82796540u;    // PE 0x8279B340, INTERIOR, 0 direct callers

// Guest data the probe reads. All of it is read-only for the probe.
inline constexpr uint32_t kCharTable = 0x836F38D0u;   // 9 character pointers, one per slot
inline constexpr int kSlots = 9;
inline constexpr uint32_t kMatchClock = 0x836F3928u;  // frames since the bell, 0 outside a match
inline constexpr uint32_t kFinishWord = 0x8376ACCCu;  // committed finish type (6 = submission)
inline constexpr uint32_t kFinishWinner = 0x8376E3ECu;  // winner slot byte, committed by the mapper
inline constexpr uint32_t kFinishLoser = 0x8376E3EDu;   // loser slot byte, committed by the mapper
inline constexpr uint32_t kJudgePtr = 0x83767B6Cu;      // the judge object, when one exists

// Character fields. Offsets are the ones the dissection and the director already use.
inline constexpr uint32_t kMoveRecordOff = 0x1Cu;   // [char+0x1C] -> record, first halfword = running move
inline constexpr uint32_t kMeterOff = 0x414u;       // float the tap-out (>= 100) and escape (>= 60) gates read
inline constexpr uint32_t kMeterPairOff = 0x418u;   // the paired float, often written the same value
inline constexpr uint32_t kSrefListOff = 0x480u;    // component list head inside the char (addi r3, char, 0x480)
inline constexpr uint32_t kDecisionOff = 1020;      // +1020 participation, +1021 kind, +1022 winner slot
inline constexpr uint32_t kSlotOff = 1220;          // char+1220 = its own slot
inline constexpr uint32_t kComOff = 3088;           // char+3088 -> COM component, word +100: 0 human, nonzero CPU
inline constexpr uint32_t kComWordOff = 100;
inline constexpr uint32_t kRoleOff = 3720;          // char+3720 = role (referee roles live here)

// The SREF component: found by tag in the list at char+0x480, its data at [node+0x18].
inline constexpr uint32_t kSrefTag = 0x53524546u;   // "SREF"
inline constexpr uint32_t kCompDataOff = 0x18u;
inline constexpr uint32_t kSrefWinnerOff = 0x24u;   // data+0x24 = winner / attacker char
inline constexpr uint32_t kSrefLoserOff = 0x28u;    // data+0x28 = loser / defender char, cleared after a decision
inline constexpr uint32_t kSrefFloatAOff = 0x94u;   // data+0x94 / +0x9C: floats compared to 240.0 elsewhere,
inline constexpr uint32_t kSrefFloatBOff = 0x9Cu;   // writer and meaning unproven; logged as read

inline constexpr uint32_t kHoldMoveFirst = 58000;
inline constexpr uint32_t kHoldMoveLast = 58398;
inline bool IsHoldMove(uint32_t move) { return move >= kHoldMoveFirst && move <= kHoldMoveLast; }

inline std::string Hex(uint32_t v) {
  char buf[11];
  std::snprintf(buf, sizeof buf, "0x%08X", v);
  return buf;
}

// A float as the value and its raw bits, so a NaN or a denormal still reads exactly.
inline std::string FloatText(uint32_t bits) {
  float f;
  std::memcpy(&f, &bits, sizeof f);
  char buf[40];
  std::snprintf(buf, sizeof buf, "%.2f/%s", double(f), Hex(bits).c_str());
  return buf;
}

// One character as the probe read it. readable is false when the pointer failed the guest-range
// check, in which case every other field is 0 and the line says so instead of guessing.
struct CharSnap {
  uint32_t ch = 0;
  int table_slot = -1;      // slot-table index the char was found at, -1 when named by a pointer
  bool readable = false;
  uint32_t slot_word = 0;   // [char+1220]
  uint32_t role = 0;        // [char+3720]
  bool com_ok = false;      // the COM component pointer was readable
  uint32_t com = 0;         // [[char+3088]+100]: 0 human-driven, nonzero CPU-driven
  uint32_t move = 0;        // running move id, 0 when the record chain is unreadable
  uint32_t meter_bits = 0;      // [char+0x414]
  uint32_t meter_pair_bits = 0; // [char+0x418]
  uint32_t decision[3] = {0, 0, 0};  // bytes at +1020 / +1021 / +1022
};

inline std::string CharText(const char* label, const CharSnap& s) {
  std::string out = std::string(label) + "=" + Hex(s.ch);
  if (!s.readable) return out + " (unreadable)";
  out += " slot=" + std::to_string(s.table_slot) + "/" + std::to_string(s.slot_word);
  out += " role=" + std::to_string(s.role);
  out += " com=" + (s.com_ok ? std::to_string(s.com) : std::string("?"));
  out += " move=" + std::to_string(s.move);
  out += " meter=" + FloatText(s.meter_bits) + " pair=" + FloatText(s.meter_pair_bits);
  out += " dec=" + std::to_string(s.decision[0]) + "/" + std::to_string(s.decision[1]) + "/" +
         std::to_string(s.decision[2]);
  return out;
}

// One SREF component as read from its owner char. found is false when the tag walk found no
// node; armed means winner or loser is set, which is the state the script gates act on.
struct SrefSnap {
  uint32_t owner = 0;
  int owner_slot = -1;
  bool found = false;
  uint32_t node = 0;
  uint32_t data = 0;
  uint32_t winner = 0;  // [data+0x24]
  uint32_t loser = 0;   // [data+0x28]
  uint32_t float_a_bits = 0;  // [data+0x94]
  uint32_t float_b_bits = 0;  // [data+0x9C]
  bool Armed() const { return found && (winner != 0 || loser != 0); }
};

inline std::string SrefText(const SrefSnap& s) {
  std::string out = "sref owner=" + Hex(s.owner) + " slot=" + std::to_string(s.owner_slot);
  if (!s.found) return out + " (none)";
  out += " node=" + Hex(s.node) + " data=" + Hex(s.data);
  out += " winner=" + Hex(s.winner) + " loser=" + Hex(s.loser);
  out += " f94=" + FloatText(s.float_a_bits) + " f9c=" + FloatText(s.float_b_bits);
  return out;
}

// The finish/judge globals, read around a decision so the commit is visible in the same lines.
struct FinishSnap {
  uint32_t finish = 0;        // [0x8376ACCC]
  uint32_t winner_byte = 0;   // [0x8376E3EC]
  uint32_t loser_byte = 0;    // [0x8376E3ED]
  uint32_t judge = 0;         // [0x83767B6C]
  bool judge_ok = false;
  uint32_t judge_words[3] = {0, 0, 0};  // [judge+72] / [judge+80] / [judge+92]
};

inline std::string FinishText(const FinishSnap& s) {
  std::string out = "finish=" + std::to_string(s.finish) + " win_byte=" + std::to_string(s.winner_byte) +
                    " lose_byte=" + std::to_string(s.loser_byte) + " judge=" + Hex(s.judge);
  if (s.judge_ok)
    out += " judge72/80/92=" + std::to_string(s.judge_words[0]) + "/" + std::to_string(s.judge_words[1]) + "/" +
           std::to_string(s.judge_words[2]);
  return out;
}

// First-seen notes, before any filter: a caller or kind that has never been seen always leaves
// a line, so silence in the log means the hook never ran, not that a filter ate it.
inline bool NoteRecorderSite(uint32_t lr, uint32_t kind) {
  static std::mutex mutex;
  static std::set<std::pair<uint32_t, uint32_t>> seen;
  const std::lock_guard<std::mutex> lock(mutex);
  return seen.emplace(lr, kind).second;
}
inline bool NoteScriptSite(uint32_t fn, uint32_t lr) {
  static std::mutex mutex;
  static std::set<std::pair<uint32_t, uint32_t>> seen;
  const std::lock_guard<std::mutex> lock(mutex);
  return seen.emplace(fn, lr).second;
}

// The recorder line: every call is logged (decisions are rare), before and after the original,
// so a refused or already-decided call is visible too. first marks a new (caller, kind) pair.
inline std::string RecorderText(uint32_t lr, uint32_t loser, uint32_t kind, uint32_t winner_slot, uint32_t clock,
                                bool first, const uint32_t (&dec_before)[3], const uint32_t (&dec_after)[3]) {
  std::string out = "recorder 825B3A00 from " + Hex(lr) + ": loser=" + Hex(loser) + " kind=" + std::to_string(kind) +
                    " winner_slot=" + std::to_string(winner_slot) + " clk=" + std::to_string(clock);
  if (first) out += " first=1";
  out += " dec " + std::to_string(dec_before[0]) + "/" + std::to_string(dec_before[1]) + "/" +
         std::to_string(dec_before[2]) + " -> " + std::to_string(dec_after[0]) + "/" +
         std::to_string(dec_after[1]) + "/" + std::to_string(dec_after[2]);
  return out;
}

// The script-hook line (tap-out / escape). r3 is the script argument, not a char; the armed
// SREF scan in the lines after it names the chars. before/after are the armed counts around the
// original, so a decision that clears the loser shows as armed 1 -> 0.
inline std::string ScriptText(const char* name, uint32_t fn, uint32_t lr, uint32_t arg, uint32_t result,
                              uint32_t clock, bool first, int armed_before, int armed_after) {
  std::string out = std::string(name) + " " + Hex(fn) + " from " + Hex(lr) + ": arg=" + Hex(arg) +
                    " -> " + std::to_string(result) + " clk=" + std::to_string(clock);
  if (first) out += " first=1";
  out += " armed " + std::to_string(armed_before) + " -> " + std::to_string(armed_after);
  return out;
}

// A script hook may be called every frame while a hold runs, so detail lines are throttled:
// the first call, a new caller, a changed signature (armed pair or a meter crossing an integer)
// or one second since the last line all log; anything else stays quiet. The original always
// runs either way - the throttle only decides whether a line is written.
struct ScriptThrottle {
  uint64_t signature = 0;
  uint64_t last_ms = 0;
  bool logged = false;
  bool ShouldLog(uint64_t sig, uint64_t now_ms, bool first) {
    if (!first && logged && sig == signature && now_ms - last_ms < 1000) return false;
    signature = sig;
    last_ms = now_ms;
    logged = true;
    return true;
  }
};

// The tick sampler's state: while any char plays a hold move, one sample a second, plus a line
// when the hold starts and when it ends. Outside a hold it costs the slot scan and nothing else.
struct HoldSampler {
  bool active = false;
  uint32_t holder = 0;
  uint64_t last_ms = 0;
  enum class Event { kNone, kStarted, kSample, kEnded };
  Event Update(bool hold_now, uint32_t holder_now, uint64_t now_ms) {
    if (!hold_now) {
      if (!active) return Event::kNone;
      active = false;
      holder = 0;
      return Event::kEnded;
    }
    if (!active) {
      active = true;
      holder = holder_now;
      last_ms = now_ms;
      return Event::kStarted;
    }
    holder = holder_now;
    if (now_ms - last_ms < 1000) return Event::kNone;
    last_ms = now_ms;
    return Event::kSample;
  }
};

inline std::string HoldEventText(const char* what, uint32_t clock) {
  return std::string("hold ") + what + " clk=" + std::to_string(clock);
}

}  // namespace wwe2k14::breakpoint_probe
