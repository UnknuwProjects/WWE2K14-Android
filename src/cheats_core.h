// wwe2k14 - the CHEATS tab's rule (the in-game panel's CHEATS tab): what each toggle does to a live match, in a header of its
// own with NO game and NO SDK includes. tools/cheats/cheats_test.cpp compiles THIS file, gives it a fake guest memory and a fake game, and drives
// every toggle (same recipe as tools/director/director_test.cpp), so the rule the game runs is the one the test checks.
//
//   INFINITE FINISHER   every human wrestler's finisher stock (char+1928) is kept at 3 with the game's own add (sub_825F4510, verb 605)
//   INFINITE SIGNATURE  every human wrestler's momentum meter (CHP data+76) is kept at 1.0 with the game's own setter (sub_825F1F10, verb 602)
//   CPU PASSIVE         every CPU-driven wrestler is made passive once per match (the director's `passive all on`, verb 513), given back on off
//   OMG RING BREAK      the OMG ring-break wish is armed for the first human seat (the director's `omg SLOT ring`, the hook of sub_825FCEB8)
//
// The numbers are the situation director's (src/situation_director_core.h): the same table, slots, offsets and verbs, reused here rather than
// copied. A team match refuses the meter and the stock (the director's team-shared rule, sub_825E7168): both are per team there, not per wrestler.
// AUTO REVERSE is not ticked here: its switch lives in src/cheats.h, and the interaction-test hook (src/reversal_probe.h) reads it
// itself — the test's own call IS the trigger (the handler only calls it while the game's reversal window is open), so the hook flips a
// 0 to a 1 for a human reverser and leaves the rest of the decision to the game. Default off: nothing runs unless a toggle is on.
// Free when idle: the glue's atomic loads, then this tick returns.
#pragma once

#include <cmath>
#include <cstdint>
#include <string>

#include "situation_director_core.h"

namespace wwe2k14::cheats {

constexpr int kPinStock = 3;        // the finisher stock the cheat keeps: the game's own cap in the director test's fake, and the OMG ring break's cost
constexpr float kFullMeter = 1.0f;  // the momentum meter full: a signature is ready

struct Flags {
  bool inf_finisher = false;
  bool inf_signature = false;
  bool cpu_passive = false;
  bool omg_ring = false;
};

// One match's working state (game thread only). A seat is re-resolved when its character pointer changes, so a new match's seats are picked up
// without a call into the game every frame.
struct Human {
  int slot = -1;
  uint32_t ch = 0;
  uint32_t data = 0;  // the CHP data pointer (the meter lives at data+76)
};
struct Runtime {
  Human humans[situation::kSlots];
  int human_count = 0;
  bool team_checked = false;
  bool team_shared = false;
  bool team_logged = false;
  bool meter_dead = false;  // the setter did not stick once this match: stop calling it
  bool stock_dead = false;  // the stock would not reach 3 once this match: stop calling it
  bool pin_logged = false;  // the first pin of this match (one log line, not one per frame)
  bool passive_applied = false;
  bool omg_armed = false;
  int omg_slot = -1;
};

// The human seats: a wrestler whose COM component's "CPU drives this wrestler" word (char+3088 -> +100) is 0. Referees never qualify
// (SlotChar refuses roles 4, 5, 6, 10), and neither does an empty slot. The CHP data pointer is resolved only when the character
// changes, so a steady match costs no game call here.
template <class E>
void ResolveHumans(E& e, Runtime& rt) {
  rt.human_count = 0;
  for (int slot = 0; slot < situation::kSlots; ++slot) {
    Human& h = rt.humans[slot];
    const uint32_t ch = e.U32(situation::kCharTable + 4u * uint32_t(slot));
    if (!e.Ok(ch)) {
      h = Human{};
      continue;
    }
    if (h.ch == ch && h.slot == slot) {  // the same wrestler as last frame: the pointer is still good
      if (h.slot >= 0) ++rt.human_count;
      continue;
    }
    h = Human{};
    uint32_t got = 0;
    if (!situation::SlotChar(e, slot, got).empty() || got != ch) continue;
    const uint32_t comp = e.U32(ch + situation::kComOff);
    if (!e.Ok(comp)) continue;
    if (e.U32(comp + situation::kComActiveOff) != 0) continue;  // CPU-driven, not a human seat
    h.slot = slot;
    h.ch = ch;
    uint32_t data = 0;
    if (situation::ChpData(e, ch, data).empty()) h.data = data;  // no CHP data: the seat still counts (OMG needs none), the pins skip it
    ++rt.human_count;
  }
}

template <class E>
void Tick(E& e, situation::State& st, const Flags& f, Runtime& rt, bool replay_playing) {
  using namespace wwe2k14::situation;
  const Gate g0 = e.GetGate();
  if (g0.seq != kSeqInGame) {
    rt = Runtime{};  // a new match starts clean: the director forgets its passives the same way
    return;
  }
  if (!f.inf_finisher && !f.inf_signature && !f.cpu_passive && !f.omg_ring && !rt.passive_applied &&
      !rt.omg_armed)
    return;  // idle: nothing to do, nothing to give back (the glue checks the same, this is the core's own guard)
  // Giving back never waits for the bell: the director's own restore rule (Run's `restore` form) allows it in sequence 9.
  if (!f.cpu_passive && rt.passive_applied) {
    Cmd c;
    c.verb = Verb::Passive, c.all = true, c.on = false;
    e.Log("cheats: CPU passive off: " + Run(e, st, c) + " clock " + e.Clock());
    rt.passive_applied = false;
  }
  if (!f.omg_ring && rt.omg_armed) {
    Cmd c;
    c.verb = Verb::Omg, c.slot = rt.omg_slot, c.on = false;
    e.Log("cheats: OMG ring break off (seat " + std::to_string(rt.omg_slot) + "): " + Run(e, st, c) + " clock " +
          e.Clock());
    rt.omg_armed = false;
    rt.omg_slot = -1;
  }
  if (replay_playing) return;  // a recording has its own verbs; the cheats stay out of it
  if (!GateVerdict(g0).empty()) return;  // the bell has not gone, the match is decided, or a scene owns it: nothing to pin yet
  ResolveHumans(e, rt);
  if ((f.inf_finisher || f.inf_signature) && !rt.team_checked) {
    rt.team_checked = true;
    rt.team_shared = e.Call(Fn::TeamShared, 0, 0, 0.0) != 0;
    if (rt.team_shared && !rt.team_logged) {
      rt.team_logged = true;
      e.Log("cheats: team-shared rules are on (team match): the meter and the stock are per team, so infinite finisher / "
            "signature stay off this match clock " +
            e.Clock());
    }
  }
  if (!rt.team_shared) {
    for (int slot = 0; slot < kSlots; ++slot) {
      const Human& h = rt.humans[slot];
      if (h.slot < 0 || h.data == 0) continue;
      if (f.inf_signature && !rt.meter_dead) {
        if (e.F32(h.data + kMeterOff) < kFullMeter) {
          e.Call(Fn::SetMeter, h.data, 0, double(kFullMeter));
          if (std::fabs(double(e.F32(h.data + kMeterOff)) - double(kFullMeter)) > 0.005) {
            rt.meter_dead = true;
            e.Log("cheats: infinite signature: the meter would not stay at 1.0 (read-back) - stopped for this match clock " +
                  e.Clock());
          }
        }
      }
      if (f.inf_finisher && !rt.stock_dead) {
        const int was = int(e.U32(h.ch + kStockOff));
        if (was < 0 || was > kMaxStock) {
          rt.stock_dead = true;
          e.Log("cheats: infinite finisher: the stock reads " + std::to_string(was) + " (not 0-" +
                std::to_string(kMaxStock) + ") - stopped for this match clock " + e.Clock());
        } else if (was < kPinStock) {
          for (int i = was; i < kPinStock; ++i) e.Call(Fn::AddStock, h.data, 0, 0.0);
          const int now = int(e.U32(h.ch + kStockOff));
          if (now != kPinStock) {
            rt.stock_dead = true;
            e.Log("cheats: infinite finisher: the stock stopped at " + std::to_string(now) + " (the game caps it there) - "
                  "stopped for this match clock " +
                  e.Clock());
          }
        }
      }
    }
    if ((f.inf_finisher || f.inf_signature) && !rt.pin_logged && rt.human_count > 0) {
      rt.pin_logged = true;
      std::string what;
      if (f.inf_finisher) what += "finisher stock at 3";
      if (f.inf_signature) what += (what.empty() ? "" : ", ") + std::string("momentum meter at 1.0");
      e.Log("cheats: on (" + what + ") for the human seats clock " + e.Clock());
    }
  }
  if (f.cpu_passive && !rt.passive_applied) {
    Cmd c;
    c.verb = Verb::Passive, c.all = true, c.on = true;
    e.Log("cheats: CPU passive on: " + Run(e, st, c) + " clock " + e.Clock());
    rt.passive_applied = true;
  }
  if (f.omg_ring && !rt.omg_armed && rt.human_count > 0) {
    int seat = -1;
    for (int slot = 0; slot < kSlots; ++slot)
      if (rt.humans[slot].slot >= 0) {
        seat = rt.humans[slot].slot;
        break;
      }
    if (seat >= 0) {
      Cmd c;
      c.verb = Verb::Omg, c.slot = seat, c.on = true;
      e.Log("cheats: OMG ring break on (seat " + std::to_string(seat) + "): " + Run(e, st, c) + " clock " + e.Clock());
      rt.omg_armed = true;
      rt.omg_slot = seat;
    }
  }
}

}  // namespace wwe2k14::cheats
