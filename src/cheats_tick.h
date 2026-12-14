// wwe2k14 - the CHEATS tab's tick (the in-game panel's CHEATS tab): the glue between the panel's toggles (src/cheats.h) and the
// rule (src/cheats_core.h). Registered into scene_director.h's hook from wwe2k14_app.h, next to the situation director's tick;
// the owner tick calls it once a frame, after the director's verbs. Free when idle: five atomic loads, then it returns.
// The flags are the launcher's --wwe2k14_cheat_* (src/cvars/cvars_4.cpp, default off), read once at the first frame.
//
// Session 122 (the strike probe): the tick also samples the right trigger once a frame, before the idle early-return
// below, and logs each rising edge with the match clock (src/reversal_probe_core.h RTEdgeText). The user's RT
// reversals leave no trace in any hook, so the edge log is what lets the next round name the move that starts right
// after a press. Only a rising edge logs (holding RT costs no lines), and only in a match (a nonzero clock): the
// owner tick also runs in the menus, and a menu press carries no reversal.
#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include "cheats.h"
#include "cheats_core.h"
#include "input_script.h"    // wwe2k14::RightTriggerNow (the RT as the game sees it)
#include "replay_verbs.h"
#include "reversal_probe.h"  // reversal_probe::RTEdgeText / ReadU32 / kMatchClock (the strike probe's edge log)
#include "scene_director.h"  // g_cheats_tick
#include "situation_director.h"

REXCVAR_DECLARE(bool, wwe2k14_cheat_inf_finisher);
REXCVAR_DECLARE(bool, wwe2k14_cheat_inf_signature);
REXCVAR_DECLARE(bool, wwe2k14_cheat_cpu_passive);
REXCVAR_DECLARE(bool, wwe2k14_cheat_omg_ring);

REXCVAR_DECLARE(bool, wwe2k14_cheat_auto_reverse);

namespace wwe2k14::cheats {

// Game thread only.
inline Runtime g_runtime;
inline bool g_seeded = false;

inline void Tick(PPCContext& ctx, uint8_t* base) {
  if (!g_seeded) {  // the launcher's flags, once: a toggle picked last run is on before the panel is ever opened
    g_seeded = true;
    ApplyAll(REXCVAR_GET(wwe2k14_cheat_inf_finisher), REXCVAR_GET(wwe2k14_cheat_inf_signature),
             REXCVAR_GET(wwe2k14_cheat_cpu_passive), REXCVAR_GET(wwe2k14_cheat_omg_ring),
             REXCVAR_GET(wwe2k14_cheat_auto_reverse));
    if (AnyOn()) REXLOG_INFO("[wwe2k14][cheats] seeded from the launcher flags (a toggle was on when the game started)");
  }
  // Session 122 (the strike probe): sample the right trigger once per frame, BEFORE the idle early-return
  // below, so the edge is logged even when no cheat is on. Only a rising edge (released -> pressed) logs one
  // line, with the match clock so the next round can read the move that starts right after it; holding RT logs
  // nothing more. The trigger is read through RightTriggerNow(), the same override the game polls (pad 0);
  // -1 means no pad and counts as released. The log is gated on a nonzero clock (in a match): the owner tick
  // also runs in the menus, and a menu press carries no reversal. The edge state still updates outside a
  // match, so a press held from a menu into the bell does not log a stale edge.
  // Session 124 (beta.7, the post-edge window): the edge's match clock is also recorded into the probe
  // session, so a move that starts within 120 frames after the press is logged every hit whatever its id
  // (src/reversal_probe.h OnMoveStart) — the beta.6 probe only did that for moves under 1000.
  {
    static int prev_rt = 0;
    const int now = wwe2k14::RightTriggerNow();
    const uint32_t clock = reversal_probe::ReadU32(reversal_probe::kMatchClock);
    if (prev_rt <= 0 && now > 0 && clock != 0) {
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", reversal_probe::RTEdgeText(now, clock));
      reversal_probe::Session().NoteEdge(clock);
    }
    prev_rt = now;
  }
  // Session 158 (the Breaking Point probe): sample the submission hold once a second while one
  // runs, before the idle early-return below, so the probe logs with every cheat off. Log-only:
  // it reads the slot table and the SREF components and writes nothing (src/breakpoint_probe.h).
  breakpoint_probe::TickSample(ctx, base);
  // Session 164 (the grapple-freeze watchdog): drive the silent-move watchdog once a frame,
  // before the idle early-return below, so it runs with every cheat off. Log-only: it reads
  // the match clock and both wrestlers' state words and writes nothing (src/reversal_probe.h).
  reversal_probe::FreezeTick(ctx, base);
  if (!AnyOn() && !g_runtime.passive_applied && !g_runtime.omg_armed) return;  // idle: nothing to do, nothing to give back
  situation::GameEnv env(ctx, base);
  Tick(env, situation::g_state, ReadFlags(), g_runtime, replay::verbs::Playing());
}

inline const bool g_registered = (scene_director::g_cheats_tick = &Tick, true);

}  // namespace wwe2k14::cheats
