// wwe2k14 - the reversal probe's hooks (the Auto Reverse hunt): four read-only hooks that name the game's reversal decision from
// a phone match. Included once, from src/situation_director.h, next to the OMG hook. Every hook calls the original and only reads
// and logs; nothing is written to the game, so a match with the probe plays exactly like a match without it. Each log fires only
// when a reversal is actually happening (the executor's two calls, a move-1250 start), so an ordinary match stays
// quiet. The constants, the filters and the log lines are src/reversal_probe_core.h; the exact phone procedure is
// work/auto-reverse-report.md. Once the trace names the target, this probe comes out and the real Auto Reverse hook goes in.
// v0.6.7: a fourth hook (the state match, sub_825DB0C0) was here and is gone — its CONFIG thunk aborted the game on every
// match entrance, so the address left the manifest and the hook went with it. See work/v066-crash-report.md.
// v0.6.7 re-addressing: the three hook addresses below are codegen VAs (flat mapping: VA = image base + file offset).
// The hunt read them off the disc image through its PE section table, which is 0x4E00 too high for .text, so each
// address here is the hunt's address minus 0x4E00 (work/v067-readdress-report.md).
// Round 4 (the widened probe): the executor model did not fire on the phone — runs 020 and 021 logged zero reversal lines
// although the user reversed once, and the test call inside each executor case is unconditional, so the silence proves those
// cases never ran (work/reversal-probe-dead-report.md). The hooks below therefore also record first-seen notes — every test
// site that ever calls and every move that ever starts — so one phone match shows what actually runs instead. The executor
// and move-1250 lines are unchanged and still log every hit; the first-seen lines are one per distinct site or move.
// Round 5 (the refined probe): the executor model is dead in live play — run 023 logged zero executor-site lines and zero
// move-1250 lines although the user reversed several times (work/auto-reverse-round2-report.md). The live path is the
// paired-move assignment: sub_824EEAB8 assigns a move to each of two wrestlers through sub_82670268, bypassing the two
// single-char starters, so the moves it assigns were invisible to the probe. The fourth hook below logs every paired-move
// assignment, and the interaction-test hook now also logs every nonzero return (any site, every hit), so one phone match
// pins both the triggering site and the pair. The new hook needs no manifest entry: codegen already emits the thunk for
// sub_824EEAB8 (159 direct `bl` callers), and the emitted code is the real function, not a fragment
// (work/auto-reverse-round2-report.md). The follow-up dispatcher sub_82602588 stays unhooked on purpose: its body spans
// past its .pdata entry's end, the exact pattern that crashed the game with the state match, and its switch value is not
// needed to pin the reversal — the pair log and the nonzero log do that.
//
// The precedent that a hook fires here at all: sub_825FCEB8 (the OMG hook's test) has no direct `bl` caller in .text either —
// the game reaches these functions through its object dispatch (34,800 `bctrl` sites) — and the OMG hook still fires in production.
#pragma once

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include <cstdint>

#include "reversal_probe_core.h"

REX_EXTERN(__imp__sub_82655818);  // the interaction test: (A, ?, ?, ?, ?) -> 0 / 1 / 2; the executor's reversal sites call it (46 callers)
REX_EXTERN(__imp__sub_825370C8);  // start a move: (char, ?, move in r5) -> the move
REX_EXTERN(__imp__sub_82537040);  // start a move, variant byte in r6: (char, ?, move in r5, variant in r6) -> the move
REX_EXTERN(__imp__sub_824EEAB8);  // assign a paired move: (first char, second char, move in r5, move in r6) -> the pair

namespace wwe2k14::reversal_probe {

inline void OnInteractionTest(PPCContext& ctx, uint8_t* base) {
  const uint32_t lr = uint32_t(ctx.lr);
  const uint32_t a = uint32_t(ctx.r3.u64), b = uint32_t(ctx.r4.u64), c = uint32_t(ctx.r5.u64), d = uint32_t(ctx.r6.u64),
                 e = uint32_t(ctx.r7.u64);
  __imp__sub_82655818(ctx, base);
  const uint32_t result = ctx.r3.u32;
  if (IsExecutorReversalSite(lr)) {
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", ExecutorSiteText(lr, a, b, c, d, e, result));
  } else {
    const bool first = NoteTestSite(lr);
    if (result != 0) {
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", NonzeroTestText(lr, a, b, c, d, e, result));
    } else if (first) {
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", TestSiteFirstSeenText(lr, a, b, c, d, e, result));
    }
  }
}

inline void OnPairAssign(PPCContext& ctx, uint8_t* base) {
  const uint32_t a = uint32_t(ctx.r3.u64), b = uint32_t(ctx.r4.u64), move_x = uint32_t(ctx.r5.u64),
                 move_y = uint32_t(ctx.r6.u64), lr = uint32_t(ctx.lr);
  __imp__sub_824EEAB8(ctx, base);
  REXLOG_INFO("[wwe2k14][reversal-probe] {}", PairAssignText(a, b, move_x, move_y, lr));
}

inline void OnMoveStart(PPCContext& ctx, uint8_t* base, void (*original)(PPCContext&, uint8_t*), const char* fn, bool has_variant) {
  const uint32_t move = ctx.r5.u32;
  if (!IsReversalMove(move)) {
    const uint32_t ch = uint32_t(ctx.r3.u64), target = uint32_t(ctx.r4.u64), variant = has_variant ? uint32_t(ctx.r6.u64) : 0,
                   lr = uint32_t(ctx.lr);
    original(ctx, base);
    if (NoteMoveStart(fn, move)) {
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", MoveFirstSeenText(fn, move, ch, target, variant, lr));
    }
    return;
  }
  const uint32_t ch = uint32_t(ctx.r3.u64), target = uint32_t(ctx.r4.u64), variant = has_variant ? uint32_t(ctx.r6.u64) : 0,
                 lr = uint32_t(ctx.lr);
  original(ctx, base);
  REXLOG_INFO("[wwe2k14][reversal-probe] {}", MoveStartText(fn, ch, target, variant, lr));
}

}  // namespace wwe2k14::reversal_probe

// ORIGINAL-IN: the probe's hooks (each calls the original; the probe only reads and logs).
REX_HOOK_RAW(sub_82655818) { wwe2k14::reversal_probe::OnInteractionTest(ctx, base); }
REX_HOOK_RAW(sub_825370C8) { wwe2k14::reversal_probe::OnMoveStart(ctx, base, __imp__sub_825370C8, "825370C8", false); }
REX_HOOK_RAW(sub_82537040) { wwe2k14::reversal_probe::OnMoveStart(ctx, base, __imp__sub_82537040, "82537040", true); }
REX_HOOK_RAW(sub_824EEAB8) { wwe2k14::reversal_probe::OnPairAssign(ctx, base); }
