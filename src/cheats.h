// wwe2k14 - the CHEATS tab's live switches (the in-game panel's CHEATS tab, src/launcher_mobile/ingame_panel.h).
// Five atomics, one per toggle: the panel (UI thread) writes them, the cheats tick (game thread, src/cheats_tick.h) reads them.
// The launcher seeds them from its flags at the first frame, so a toggle picked last run is already on before the panel is ever opened;
// the panel writes them again at every open from launcher_settings.json, so a direct start without the launcher still picks them up.
// All off by default: a fresh process runs an honest match until something says otherwise.
// AUTO REVERSE is the exception to the tick: the interaction-test hook (src/reversal_probe.h) reads its switch itself,
// so a toggle flipped mid-match takes effect at the next reversal window, with no frame of tick latency.
#pragma once

#include <atomic>

#include "cheats_core.h"

namespace wwe2k14::cheats {

inline std::atomic<bool> g_inf_finisher{false};
inline std::atomic<bool> g_inf_signature{false};
inline std::atomic<bool> g_cpu_passive{false};
inline std::atomic<bool> g_omg_ring{false};
inline std::atomic<bool> g_auto_reverse{false};

inline void SetInfFinisher(bool on) { g_inf_finisher.store(on, std::memory_order_release); }
inline void SetInfSignature(bool on) { g_inf_signature.store(on, std::memory_order_release); }
inline void SetCpuPassive(bool on) { g_cpu_passive.store(on, std::memory_order_release); }
inline void SetOmgRing(bool on) { g_omg_ring.store(on, std::memory_order_release); }
inline void SetAutoReverse(bool on) { g_auto_reverse.store(on, std::memory_order_release); }

inline void ApplyAll(bool finisher, bool signature, bool cpu_passive, bool omg_ring, bool auto_reverse) {
  SetInfFinisher(finisher);
  SetInfSignature(signature);
  SetCpuPassive(cpu_passive);
  SetOmgRing(omg_ring);
  SetAutoReverse(auto_reverse);
}

inline Flags ReadFlags() {
  Flags f;
  f.inf_finisher = g_inf_finisher.load(std::memory_order_acquire);
  f.inf_signature = g_inf_signature.load(std::memory_order_acquire);
  f.cpu_passive = g_cpu_passive.load(std::memory_order_acquire);
  f.omg_ring = g_omg_ring.load(std::memory_order_acquire);
  return f;
}

inline bool AnyOn() {
  return g_inf_finisher.load(std::memory_order_relaxed) || g_inf_signature.load(std::memory_order_relaxed) ||
         g_cpu_passive.load(std::memory_order_relaxed) || g_omg_ring.load(std::memory_order_relaxed) ||
         g_auto_reverse.load(std::memory_order_relaxed);
}

}  // namespace wwe2k14::cheats
