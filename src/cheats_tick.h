// wwe2k14 - the CHEATS tab's tick (the in-game panel's CHEATS tab): the glue between the panel's toggles (src/cheats.h) and the
// rule (src/cheats_core.h). Registered into scene_director.h's hook from wwe2k14_app.h, next to the situation director's tick;
// the owner tick calls it once a frame, after the director's verbs. Free when idle: five atomic loads, then it returns.
// The flags are the launcher's --wwe2k14_cheat_* (src/cvars/cvars_4.cpp, default off), read once at the first frame.
// AUTO REVERSE is not ticked here: its hooks read the switch themselves (src/auto_reverse.h).
#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include "cheats.h"
#include "cheats_core.h"
#include "replay_verbs.h"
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
  if (!AnyOn() && !g_runtime.passive_applied && !g_runtime.omg_armed) return;  // idle: nothing to do, nothing to give back
  situation::GameEnv env(ctx, base);
  Tick(env, situation::g_state, ReadFlags(), g_runtime, replay::verbs::Playing());
}

inline const bool g_registered = (scene_director::g_cheats_tick = &Tick, true);

}  // namespace wwe2k14::cheats
