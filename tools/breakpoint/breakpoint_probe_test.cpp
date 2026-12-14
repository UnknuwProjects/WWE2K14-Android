// The unit of src/breakpoint_probe_core.h (pure: no SDK, no game).
//   g++ -std=c++20 -I src tools/breakpoint/breakpoint_probe_test.cpp -o breakpoint_probe_test && ./breakpoint_probe_test
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "breakpoint_probe_core.h"

using namespace wwe2k14::breakpoint_probe;

static int fails = 0, passes = 0;
static void Check(bool ok, const std::string& what) {
  (ok ? passes : fails)++;
  if (!ok) std::printf("FAIL: %s\n", what.c_str());
}

static bool Has(const std::string& t, const char* s) { return t.find(s) != std::string::npos; }

static uint32_t Bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, sizeof u);
  return u;
}

int main() {
  // the hooked entries are flat (codegen) addresses: PE minus 0x4E00 for .text
  Check(kRecorderFn == 0x825B3A00u && kRecorderFn + 0x4E00u == 0x825B8800u, "recorder flat/PE pair");
  Check(kTapOutFn == 0x82796C70u && kTapOutFn + 0x4E00u == 0x8279BA70u, "tap-out flat/PE pair");
  Check(kEscapeFn == 0x82796540u && kEscapeFn + 0x4E00u == 0x8279B340u, "escape flat/PE pair");
  Check(kSrefTag == 0x53524546u, "the SREF tag");

  // the hold class is exactly 58000..58398
  Check(!IsHoldMove(57999) && IsHoldMove(58000) && IsHoldMove(58398) && !IsHoldMove(58399),
        "hold move range edges");
  Check(!IsHoldMove(0) && !IsHoldMove(2024), "non-hold moves stay out");

  // a char line carries slot, role, COM word, move, both meter floats with raw bits, decision bytes
  CharSnap ch;
  ch.ch = 0x456BAF10u;
  ch.table_slot = 1;
  ch.readable = true;
  ch.slot_word = 1;
  ch.role = 0;
  ch.com_ok = true;
  ch.com = 0;
  ch.move = 2025;
  ch.meter_bits = Bits(87.5f);
  ch.meter_pair_bits = Bits(87.5f);
  ch.decision[0] = 1;
  const std::string line = CharText("char", ch);
  Check(Has(line, "char=0x456BAF10") && Has(line, "slot=1/1") && Has(line, "com=0") && Has(line, "move=2025"),
        "char line identity fields");
  Check(Has(line, "meter=87.50/0x42AF0000") && Has(line, "dec=1/0/0"), "char line meter and decision bytes");
  CharSnap unreadable;
  unreadable.ch = 0x10u;
  Check(CharText("char", unreadable) == "char=0x00000010 (unreadable)", "unreadable char says so");
  CharSnap no_com = ch;
  no_com.com_ok = false;
  Check(Has(CharText("char", no_com), "com=?"), "unreadable COM word is a question mark, not a human");

  // an SREF line names owner, winner, loser and the two unproven floats; armed needs a named char
  SrefSnap sref;
  sref.owner = 0x45577710u;
  sref.owner_slot = 0;
  sref.found = true;
  sref.node = 0x11111111u;
  sref.data = 0x22222222u;
  sref.winner = 0x45577710u;
  sref.loser = 0x456BAF10u;
  sref.float_a_bits = Bits(240.0f);
  Check(sref.Armed() && Has(SrefText(sref), "winner=0x45577710") && Has(SrefText(sref), "loser=0x456BAF10") &&
            Has(SrefText(sref), "f94=240.00/"),
        "armed SREF line");
  SrefSnap idle = sref;
  idle.winner = idle.loser = 0;
  Check(!idle.Armed(), "an SREF naming nobody is not armed");
  SrefSnap none;
  none.owner = 0x45577710u;
  Check(!none.Armed() && Has(SrefText(none), "(none)"), "a missing SREF says so");

  // recorder and script lines: caller, kind, first-seen mark, before/after state
  const uint32_t before[3] = {1, 0, 0};
  const uint32_t after[3] = {1, 2, 0};
  const std::string rec = RecorderText(0x82796D18u, 0x456BAF10u, 2, 0, 27000, true, before, after);
  Check(Has(rec, "recorder 825B3A00 from 0x82796D18") && Has(rec, "kind=2") && Has(rec, "first=1") &&
            Has(rec, "dec 1/0/0 -> 1/2/0"),
        "recorder line");
  const std::string script = ScriptText("tap-out", kTapOutFn, 0x82C00000u, 0x33333333u, 0, 27000, false, 1, 0);
  Check(Has(script, "tap-out 0x82796C70 from 0x82C00000") && Has(script, "armed 1 -> 0") && !Has(script, "first=1"),
        "script line");

  // first-seen notes fire once per (caller, kind) and once per (function, caller)
  Check(NoteRecorderSite(0x82796D18u, 2) && !NoteRecorderSite(0x82796D18u, 2), "recorder first-seen once");
  Check(NoteRecorderSite(0x82796D18u, 8), "a new kind from the same caller is first-seen again");
  Check(NoteScriptSite(kTapOutFn, 0x82C00000u) && !NoteScriptSite(kTapOutFn, 0x82C00000u),
        "script first-seen once");
  Check(NoteScriptSite(kEscapeFn, 0x82C00000u), "the same caller at the other script entry is first-seen");

  // the script throttle: first call and signature changes log, repeats wait a second
  ScriptThrottle throttle;
  Check(throttle.ShouldLog(10, 0, true), "throttle: first call logs");
  Check(!throttle.ShouldLog(10, 500, false), "throttle: same signature inside a second stays quiet");
  Check(throttle.ShouldLog(11, 600, false), "throttle: a changed signature logs at once");
  Check(!throttle.ShouldLog(11, 1500, false), "throttle: still quiet before the second is up");
  Check(throttle.ShouldLog(11, 1600, false), "throttle: a second later logs again");
  Check(throttle.ShouldLog(11, 1700, true), "throttle: a first-seen caller always logs");

  // the hold sampler: start and end lines, one sample a second in between, quiet outside
  HoldSampler sampler;
  Check(sampler.Update(false, 0, 0) == HoldSampler::Event::kNone, "sampler: quiet with no hold");
  Check(sampler.Update(true, 0x45577710u, 100) == HoldSampler::Event::kStarted, "sampler: hold start");
  Check(sampler.Update(true, 0x45577710u, 600) == HoldSampler::Event::kNone, "sampler: inside the second");
  Check(sampler.Update(true, 0x45577710u, 1100) == HoldSampler::Event::kSample, "sampler: one second sample");
  Check(sampler.Update(true, 0x45577710u, 2000) == HoldSampler::Event::kNone, "sampler: next second not up yet");
  Check(sampler.Update(false, 0, 2100) == HoldSampler::Event::kEnded, "sampler: hold end");
  Check(sampler.Update(false, 0, 2200) == HoldSampler::Event::kNone, "sampler: quiet again after the end");
  Check(sampler.Update(true, 0x45577710u, 2300) == HoldSampler::Event::kStarted, "sampler: a second hold starts");

  std::printf("%d passed, %d failed\n", passes, fails);
  return fails ? 1 : 0;
}
