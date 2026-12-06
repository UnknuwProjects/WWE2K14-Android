// wwe2k14 - the reversal probe's hooks (the Auto Reverse hunt): four read-only hooks that name the game's reversal decision from
// a phone match. Included once, from src/situation_director.h, next to the OMG hook. Every hook calls the original and only reads
// and logs; nothing is written to the game, so a match with the probe plays exactly like a match without it. Each log fires only
// when a reversal is actually happening (the executor's two calls, a move-1250 start, a state match), so an ordinary match stays
// quiet. The constants, the filters and the log lines are src/reversal_probe_core.h; the exact phone procedure is
// work/auto-reverse-report.md. Once the trace names the target, this probe comes out and the real Auto Reverse hook goes in.
//
// The precedent that a hook fires here at all: sub_825FCEB8 (the OMG hook's test) has no direct `bl` caller in .text either —
// the game reaches these functions through its object dispatch (34,800 `bctrl` sites) — and the OMG hook still fires in production.
#pragma once

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include <cstdint>

#include "reversal_probe_core.h"
#include "scenario.h"  // U32, U8, Guest

REX_EXTERN(__imp__sub_8265A618);  // the interaction test: (A, ?, ?, ?, ?) -> 0 / 1 / 2; the executor's reversal sites call it (47 callers)
REX_EXTERN(__imp__sub_8253BEC8);  // start a move: (char, ?, move in r5) -> the move
REX_EXTERN(__imp__sub_8253BE40);  // start a move, variant byte in r6: (char, ?, move in r5, variant in r6) -> the move
REX_EXTERN(__imp__sub_825DB0C0);  // the state match: (A, B) -> 0 / 1 / 2; [B+0x4C4] == [A+0x28], [A+0x24] == the act

namespace wwe2k14::reversal_probe {

inline bool Plausible(uint32_t p) { return p >= 0x10000 && p < 0xC0000000u; }
inline uint32_t Rd(uint32_t a) { return Plausible(a) && (a & 3u) == 0 ? scenario::U32(a) : 0; }
inline uint32_t Rb(uint32_t a) { return Plausible(a) ? scenario::U8(a) : 0; }

inline void OnInteractionTest(PPCContext& ctx, uint8_t* base) {
  const uint32_t lr = uint32_t(ctx.lr);
  const uint32_t a = uint32_t(ctx.r3.u64), b = uint32_t(ctx.r4.u64), c = uint32_t(ctx.r5.u64), d = uint32_t(ctx.r6.u64),
                 e = uint32_t(ctx.r7.u64);
  __imp__sub_8265A618(ctx, base);
  if (IsExecutorReversalSite(lr)) {
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", ExecutorSiteText(lr, a, b, c, d, e, ctx.r3.u32));
  }
}

inline void OnMoveStart(PPCContext& ctx, uint8_t* base, void (*original)(PPCContext&, uint8_t*), const char* fn, bool has_variant) {
  if (!IsReversalMove(ctx.r5.u32)) {
    original(ctx, base);
    return;
  }
  const uint32_t ch = uint32_t(ctx.r3.u64), target = uint32_t(ctx.r4.u64), variant = has_variant ? uint32_t(ctx.r6.u64) : 0,
                 lr = uint32_t(ctx.lr);
  original(ctx, base);
  REXLOG_INFO("[wwe2k14][reversal-probe] {}", MoveStartText(fn, ch, target, variant, lr));
}

inline void OnStateMatch(PPCContext& ctx, uint8_t* base) {
  const uint32_t a = uint32_t(ctx.r3.u64), b = uint32_t(ctx.r4.u64);
  __imp__sub_825DB0C0(ctx, base);
  const uint32_t result = ctx.r3.u32;
  if (!IsStateMatch(result)) return;
  REXLOG_INFO("[wwe2k14][reversal-probe] {}",
              StateMatchText(a, b, Rd(a + kStateA28Off), Rd(a + kStateA24Off), Rd(b + kStateB4C4Off), result,
                             Rd(a + kStateTimerOff), Rb(b + kStateModeOff)));
}

}  // namespace wwe2k14::reversal_probe

// ORIGINAL-IN: the probe's hooks (each calls the original; the probe only reads and logs).
REX_HOOK_RAW(sub_8265A618) { wwe2k14::reversal_probe::OnInteractionTest(ctx, base); }
REX_HOOK_RAW(sub_8253BEC8) { wwe2k14::reversal_probe::OnMoveStart(ctx, base, __imp__sub_8253BEC8, "8253BEC8", false); }
REX_HOOK_RAW(sub_8253BE40) { wwe2k14::reversal_probe::OnMoveStart(ctx, base, __imp__sub_8253BE40, "8253BE40", true); }
REX_HOOK_RAW(sub_825DB0C0) { wwe2k14::reversal_probe::OnStateMatch(ctx, base); }
