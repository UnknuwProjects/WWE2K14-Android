// CHEATS tab: the unit test of src/cheats_core.h with a fake guest memory and a fake game.
//   g++ -std=c++20 -I src tools/cheats/cheats_test.cpp -o cheats_test && ./cheats_test
//   every check must PASS (exit 0)
// The fake is the director test's recipe (tools/director/director_test.cpp): the same word map, the same character layout
// written as the game's literal numbers, so a wrong constant in the core is caught. The stock cap is the same 3 the director's
// fake models; a test sets it to 1 to model a game that caps the stock lower.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "cheats_core.h"

using namespace wwe2k14::cheats;
using namespace wwe2k14::situation;

static int g_fail = 0, g_pass = 0;
static void Check(bool ok, const char* name, const std::string& detail = "") {
  std::printf("%s  %-44s %s\n", ok ? "PASS" : "FAIL", name, detail.c_str());
  (ok ? g_pass : g_fail)++;
}

// A fake guest: words in a map; the "game functions" are the same stores the real ones make (read in the listings).
struct Fake {
  std::map<uint32_t, uint32_t> mem;
  Gate gate;
  std::vector<std::string> log;
  std::vector<std::pair<int, uint64_t>> calls;  // every game call: (Fn, r3)
  bool team = false;                             // sub_825E7168: the team-shared rules are on
  int stock_cap = 3;
  bool dev = true;
  std::map<uint32_t, uint32_t> list_to_comp;  // sub_82C31CB0: the CHP component of a character's list
  struct WishCall {
    int slot;
    uint32_t ch;
    int wish;
  };
  std::vector<WishCall> wishes;  // FinisherWish calls (the glue stores the wish for the hook)
  struct OmgCall {
    int slot;
    uint32_t ch;
    bool on;
  };
  std::vector<OmgCall> omgs;  // OmgWish calls (the glue reads the gates and arms the hook)
  uint32_t U32(uint32_t a) {
    auto it = mem.find(a);
    return it == mem.end() ? 0 : it->second;
  }
  uint8_t U8(uint32_t a) { return uint8_t(U32(a & ~3u) >> (24 - 8 * (a & 3))); }  // big-endian byte lanes of the word map
  void Put8(uint32_t a, uint8_t v) {
    const int sh = 24 - 8 * int(a & 3);
    mem[a & ~3u] = (U32(a & ~3u) & ~(0xFFu << sh)) | (uint32_t(v) << sh);
  }
  void Put32(uint32_t a, uint32_t v) { mem[a] = v; }
  bool Dev() { return dev; }
  float F32(uint32_t a) {
    uint32_t u = U32(a);
    float f;
    std::memcpy(&f, &u, 4);
    return f;
  }
  bool Ok(uint32_t p) { return p >= 0x10000; }
  Gate GetGate() { return gate; }
  std::string Clock() { return "42"; }
  void Log(const std::string& s) { log.push_back(s); }
  std::string FinisherWish(int slot, uint32_t ch, int wish) {
    wishes.push_back({slot, ch, wish});
    return "fake fit";
  }
  std::string OmgWish(int slot, uint32_t ch, bool on) {
    omgs.push_back({slot, ch, on});
    return "fake gates";
  }
  uint32_t Call3(Fn f, uint64_t r3, uint64_t r4, uint64_t r5) {
    calls.push_back({int(f), r3});
    (void)r4;
    (void)r5;
    return 0;
  }
  uint32_t CallF(Fn f, uint64_t r3, double f1) {
    calls.push_back({int(f), r3});
    (void)f1;
    return 0;
  }
  double CallRetF(Fn f, uint64_t r3, uint64_t r4) {
    calls.push_back({int(f), r3});
    (void)r4;
    return 0.0;
  }
  uint32_t CallF3(Fn f, uint64_t r3, double f1, double f2, double f3) {
    calls.push_back({int(f), r3});
    (void)f1;
    (void)f2;
    (void)f3;
    return 0;
  }
  uint32_t Call(Fn f, uint64_t r3, uint64_t r4, double f1) {
    calls.push_back({int(f), r3});
    switch (f) {
      case Fn::SetComActive:
        mem[uint32_t(r3) + 100] = uint32_t(r4);
        return 0;  // stw r4,100(r3)
      case Fn::TeamShared:
        return team ? 1 : 0;
      case Fn::FindComponent:
        return r4 == 0x43485020 && list_to_comp.count(uint32_t(r3)) ? list_to_comp[uint32_t(r3)] : 0;
      case Fn::SetMeter: {  // stfs f31,76(r31): the meter is whatever arrived in f1
        float v = float(f1);
        uint32_t u;
        std::memcpy(&u, &v, 4);
        mem[uint32_t(r3) + 76] = u;
        return 0;
      }
      case Fn::AddStock: {
        uint32_t ch = mem[uint32_t(r3) + 32];
        if (int(mem[ch + 1928]) < stock_cap) mem[ch + 1928]++;
        return 0;
      }
      case Fn::RemoveStock: {
        uint32_t ch = mem[uint32_t(r3) + 32];
        if (int(mem[ch + 1928]) > 0) mem[ch + 1928]--;
        return 0;
      }
      case Fn::Alloc:
        return 0x30000000u;
      case Fn::PlaceOf:
        return 2;
      case Fn::SetBleed:
      case Fn::DimSceneCtor:
      case Fn::QueueState:
      case Fn::SetYaw:
      case Fn::FloorY:
      case Fn::Warp:
        return 0;
    }
    return 0;
  }
  // slot -> character 0x10000000 + slot * 0x10000; comp = ch + 0x1000; chp comp = ch + 0x2000, its data = ch + 0x3000 (data+32 = the character)
  void Char(int slot, uint32_t role, uint32_t cpu_word) {
    // The layout is written as the game's literal numbers (listings), NOT as the core's constants, so a wrong constant in the core is caught.
    const uint32_t ch = 0x10000000u + uint32_t(slot) * 0x10000u;
    mem[0x836F38D0u + 4u * uint32_t(slot)] = ch;
    mem[ch + 1220] = uint32_t(slot);
    mem[ch + 3720] = role;
    mem[ch + 3088] = ch + 0x1000;
    mem[ch + 0x1000 + 100] = cpu_word;
    mem[ch + 3728] = ch + 0x4000;
    list_to_comp[ch + 0x4000] = ch + 0x2000;
    mem[ch + 0x2000 + 24] = ch + 0x3000;
    mem[ch + 0x3000 + 32] = ch;
    mem[ch + 1928] = 1;
    float m = 0.25f;
    uint32_t u;
    std::memcpy(&u, &m, 4);
    mem[ch + 0x3000 + 76] = u;
  }
  float Meter(int slot) {
    const uint32_t ch = 0x10000000u + uint32_t(slot) * 0x10000u;
    return F32(ch + 0x3000 + 76);
  }
  int Stock(int slot) {
    const uint32_t ch = 0x10000000u + uint32_t(slot) * 0x10000u;
    return int(U32(ch + 1928));
  }
  uint32_t CpuWord(int slot) {
    const uint32_t ch = 0x10000000u + uint32_t(slot) * 0x10000u;
    return U32(ch + 0x1000 + 100);
  }
  int CountCalls(Fn f) {
    int n = 0;
    for (const auto& c : calls)
      if (c.first == int(f)) ++n;
    return n;
  }
  bool LogHas(const std::string& needle) {
    for (const auto& l : log)
      if (l.find(needle) != std::string::npos) return true;
    return false;
  }
  int LogCount(const std::string& needle) {
    int n = 0;
    for (const auto& l : log)
      if (l.find(needle) != std::string::npos) ++n;
    return n;
  }
};

static Gate LiveGate() {
  Gate g;
  g.seq = kSeqInGame;
  g.clock_started = true;
  return g;
}

// A match with a human in slot 0 and a CPU wrestler in slot 1.
static Fake Match() {
  Fake e;
  e.gate = LiveGate();
  e.Char(0, 0, 0);  // human
  e.Char(1, 0, 1);  // CPU-driven
  return e;
}

int main() {
  {
    // 1. Idle: every toggle off, a match running - nothing is called, nothing is written.
    Fake e = Match();
    State st;
    Runtime rt;
    Flags f;
    Tick(e, st, f, rt, false);
    Check(e.calls.empty(), "idle: no game call", "calls=" + std::to_string(e.calls.size()));
    Check(e.Meter(0) == 0.25f && e.Stock(0) == 1, "idle: meter and stock untouched");
  }
  {
    // 2. Not in a match: the toggles are on, the program is in the menus - nothing is called.
    Fake e = Match();
    e.gate.seq = 75;
    State st;
    Runtime rt;
    Flags f;
    f.inf_finisher = f.inf_signature = f.cpu_passive = f.omg_ring = true;
    Tick(e, st, f, rt, false);
    Check(e.calls.empty(), "menus: no game call");
    Check(e.Meter(0) == 0.25f && e.Stock(0) == 1, "menus: meter and stock untouched");
  }
  {
    // 3. Before the bell: the clock has not started - nothing is pinned.
    Fake e = Match();
    e.gate.clock_started = false;
    State st;
    Runtime rt;
    Flags f;
    f.inf_finisher = f.inf_signature = true;
    Tick(e, st, f, rt, false);
    Check(e.calls.empty(), "pre-bell: no game call");
  }
  {
    // 4. The pins land on the human only: slot 0's meter to 1.0 and stock to 3, slot 1 (CPU) untouched.
    Fake e = Match();
    State st;
    Runtime rt;
    Flags f;
    f.inf_finisher = f.inf_signature = true;
    Tick(e, st, f, rt, false);
    Check(e.Meter(0) == 1.0f, "pin: human meter at 1.0", "meter=" + std::to_string(e.Meter(0)));
    Check(e.Stock(0) == 3, "pin: human stock at 3", "stock=" + std::to_string(e.Stock(0)));
    Check(e.Meter(1) == 0.25f && e.Stock(1) == 1, "pin: CPU meter and stock untouched");
    Check(e.CountCalls(Fn::SetMeter) == 1, "pin: one SetMeter call");
    Check(e.CountCalls(Fn::AddStock) == 2, "pin: two AddStock calls (1 -> 3)");
    Check(e.LogCount("cheats: on (") == 1, "pin: one log line");
    Tick(e, st, f, rt, false);  // a second frame: already at target, no more calls, no more log lines
    Check(e.CountCalls(Fn::SetMeter) == 1 && e.CountCalls(Fn::AddStock) == 2, "pin: steady state is quiet");
    Check(e.LogCount("cheats: on (") == 1, "pin: still one log line");
  }
  {
    // 5. Already at target: the meter full and the stock at 3 - no call at all.
    Fake e = Match();
    e.mem[0x10000000u + 0x3000 + 76] = 0x3F800000u;  // 1.0f
    e.mem[0x10000000u + 1928] = 3;
    State st;
    Runtime rt;
    Flags f;
    f.inf_finisher = f.inf_signature = true;
    Tick(e, st, f, rt, false);
    Check(e.CountCalls(Fn::SetMeter) == 0 && e.CountCalls(Fn::AddStock) == 0, "full: no call when already at target");
  }
  {
    // 6. A team match: the team-shared rules are on - the meter and the stock stay with the game, once logged.
    Fake e = Match();
    e.team = true;
    State st;
    Runtime rt;
    Flags f;
    f.inf_finisher = f.inf_signature = true;
    Tick(e, st, f, rt, false);
    Tick(e, st, f, rt, false);
    Check(e.Meter(0) == 0.25f && e.Stock(0) == 1, "team: meter and stock untouched");
    Check(e.CountCalls(Fn::SetMeter) == 0 && e.CountCalls(Fn::AddStock) == 0, "team: no pin call");
    Check(e.LogCount("team-shared rules are on") == 1, "team: refused once, not once a frame");
    Check(e.CountCalls(Fn::TeamShared) == 1, "team: the rule is asked once per match");
  }
  {
    // 7. A game that caps the stock below 3: the tick tries, reads back, logs once, and stops calling.
    Fake e = Match();
    e.stock_cap = 1;
    State st;
    Runtime rt;
    Flags f;
    f.inf_finisher = true;
    Tick(e, st, f, rt, false);
    Check(e.Stock(0) == 1, "cap: stock stays at the game's cap");
    Check(e.CountCalls(Fn::AddStock) == 2, "cap: two tries, then it stops", "calls=" + std::to_string(e.CountCalls(Fn::AddStock)));
    Check(e.LogHas("stopped at 1"), "cap: the stop is logged");
    Tick(e, st, f, rt, false);
    Check(e.CountCalls(Fn::AddStock) == 2, "cap: no more tries on the next frame");
  }
  {
    // 8. CPU passive on, then off: the CPU word goes 1 -> 0 -> 1 (its own word, given back); the human is never touched.
    Fake e = Match();
    State st;
    Runtime rt;
    Flags f;
    f.cpu_passive = true;
    Tick(e, st, f, rt, false);
    Check(e.CpuWord(1) == 0, "passive: CPU word is 0", "word=" + std::to_string(e.CpuWord(1)));
    Check(e.CpuWord(0) == 0, "passive: human word stays 0");
    f.cpu_passive = false;
    Tick(e, st, f, rt, false);
    Check(e.CpuWord(1) == 1, "passive: CPU word given back", "word=" + std::to_string(e.CpuWord(1)));
    Check(e.LogHas("CPU passive off"), "passive: the give-back is logged");
  }
  {
    // 9. CPU passive with no CPU wrestler: refused once, not retried every frame.
    Fake e;
    e.gate = LiveGate();
    e.Char(0, 0, 0);  // human only
    State st;
    Runtime rt;
    Flags f;
    f.cpu_passive = true;
    Tick(e, st, f, rt, false);
    Tick(e, st, f, rt, false);
    Check(e.LogCount("no CPU-driven wrestler found") == 1, "passive: refused once per match");
  }
  {
    // 10. OMG: on arms the wish for the first human seat, off disarms it.
    Fake e = Match();
    State st;
    Runtime rt;
    Flags f;
    f.omg_ring = true;
    Tick(e, st, f, rt, false);
    Check(e.omgs.size() == 1 && e.omgs[0].slot == 0 && e.omgs[0].on, "omg: armed for seat 0");
    Tick(e, st, f, rt, false);  // armed already: not armed again
    Check(e.omgs.size() == 1, "omg: not re-armed every frame");
    f.omg_ring = false;
    Tick(e, st, f, rt, false);
    Check(e.omgs.size() == 2 && !e.omgs[1].on, "omg: disarmed on off");
  }
  {
    // 11. A recording playing: the cheats stay out of it, even with every toggle on.
    Fake e = Match();
    State st;
    Runtime rt;
    Flags f;
    f.inf_finisher = f.inf_signature = f.cpu_passive = f.omg_ring = true;
    Tick(e, st, f, rt, true);
    Check(e.calls.empty(), "replay: no game call");
    Check(e.omgs.empty(), "replay: no OMG wish");
  }
  {
    // 12. A referee is not a human seat: role 4, CPU word 0 - the meter is never pinned and the seat never counts.
    Fake e = Match();
    e.Char(2, 4, 0);  // referee
    State st;
    Runtime rt;
    Flags f;
    f.inf_finisher = f.inf_signature = true;
    Tick(e, st, f, rt, false);
    Check(e.Meter(2) == 0.25f && e.Stock(2) == 1, "referee: meter and stock untouched");
    Check(rt.human_count == 1, "referee: one human seat", "count=" + std::to_string(rt.human_count));
  }
  {
    // 13. A new match re-arms: the match ends, another starts, CPU passive applies again.
    Fake e = Match();
    State st;
    Runtime rt;
    Flags f;
    f.cpu_passive = true;
    Tick(e, st, f, rt, false);
    Check(e.CpuWord(1) == 0, "re-arm: passive in match one");
    e.gate.seq = 75;  // the match ends
    Tick(e, st, f, rt, false);
    e.gate.seq = kSeqInGame;  // a new match
    e.mem[0x10010000u + 0x1000 + 100] = 1;  // the new match's CPU word
    Tick(e, st, f, rt, false);
    Check(e.CpuWord(1) == 0, "re-arm: passive in match two");
  }
  {
    // 14. Decided match: nothing is pinned - but turning CPU passive off still gives the wrestler back.
    Fake e = Match();
    State st;
    Runtime rt;
    Flags f;
    f.cpu_passive = true;
    Tick(e, st, f, rt, false);
    Check(e.CpuWord(1) == 0, "decided: passive applied first");
    e.gate.g472 = 1;  // the match is decided
    f.cpu_passive = false;
    f.inf_finisher = true;
    Tick(e, st, f, rt, false);
    Check(e.CpuWord(1) == 1, "decided: the wrestler is still given back");
    Check(e.Stock(0) == 1, "decided: no pinning after the decision");
  }
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
