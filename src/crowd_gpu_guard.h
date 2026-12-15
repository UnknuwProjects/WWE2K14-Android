// Copyright (c) 2026 UnknuwProjects
// SPDX-License-Identifier: GPL-3.0-or-later
// S172: which phones may run the crowd pose + cull as GPU compute, and how
// much crowd a weak phone starts with. Pure (standard library only), so a
// host test can pin it: tools/tests/crowd_gpu_guard_test.cpp.
//
// Why: on an Infinix X689D (Mali-G52 MC2, Helio G85 class) the crowd compute
// went ACTIVE on the first crowd frame and the device was lost 0.136 s
// later, on the phone's own driver and again with a custom driver picked.
// The same phone plays with the crowd at 0% (RATA TANAH). On a Mali-G68 MC4
// with MaliSX2 the GPU crowd is proven over full matches, so that phone's
// behaviour must not move. Two separate levers, because the report cannot
// yet tell them apart:
//
//   1. Compute. The weak Mali class (G31 / G51 / G52, and the older Mali-T
//      series) never dispatches the crowd compute, whatever driver is in
//      use: the custom driver did not save the reporting phone, so a driver
//      suggestion alone is not the fix. The CPU pose and CPU instance rows
//      (the existing fallback in live_crowd.cpp) carry the crowd instead.
//      A stronger Mali whose driver still reports Vulkan below 1.2 is
//      treated the same way: that is an old stock driver, and a current
//      custom driver reports 1.2 or more, so the proven G68 + MaliSX2
//      phone (Vulkan 1.3) is untouched while an old-driver phone falls
//      back instead of losing the device.
//   2. Density. Crowd size is load and memory, not dispatch: the weak
//      class starts a launch at 30% (the SAFE MODE crowd), and any phone
//      in the 4 GB RAM class or below starts at 50% at most. This caps the
//      launch flag only; the saved slider is never rewritten, and the
//      in-game panel can still raise the density live, which is also how a
//      tester separates the two levers in one session: raise it step by
//      step with the compute off, and a failure that returns with size
//      alone is density, not dispatch.
//
// Nothing here is proven on the reporting phone yet. The caps are a safe
// starting point to test from, not a measured limit.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <string>

namespace wwe2k14::crowd_guard {

// A phone in the 4 GB class reports a MemTotal below 4096 MB (the kernel
// and the firmware keep their share), so this line catches that class and
// everything below it, and leaves the 6 GB class (about 5.6 GB reported)
// alone. 0 = unknown: no cap is guessed from a missing reading.
inline constexpr uint64_t kLowRamMb = 4096;
inline constexpr int kWeakDensityCap = 30;    // the SAFE MODE crowd (mobile_settings.h ApplyRung)
inline constexpr int kLowRamDensityCap = 50;  // the LOW preset crowd (presets.h)

// Test override (--wwe2k14_crowd_gpu_force_weak, rdr_switches.h
// kCrowdGpuForceWeak): lets a diagnostic build dispatch the crowd compute
// on a guarded phone again, to prove the guard is what changed the result.
// Never set by the launcher.
inline std::atomic<bool> g_force_weak{false};

// The Mali G number from the device name ("Mali-G52 MC2" -> 52,
// "Mali-G68 MC4" -> 68, "Immortalis-G715" -> 715). 0 = no model in the
// name. The same reading as driver_feed.h MaliModel, kept here because the
// renderer cannot include the launcher's header (it pulls in JSON); the
// host test pins both spellings of the names that matter.
inline int MaliModel(const std::string& device) {
  const size_t at = device.find("-G");
  if (at == std::string::npos) return 0;
  int n = 0;
  for (size_t i = at + 2; i < device.size() && device[i] >= '0' && device[i] <= '9'; ++i)
    n = n * 10 + (device[i] - '0');
  return n;
}

inline bool IsMali(const std::string& device) {
  return device.find("Mali") != std::string::npos || device.find("Immortalis") != std::string::npos;
}

// The weak class: the small Bifrost parts and the Mali-T series before
// them. G57 and up (Valhall) are not in it; their old-driver case is the
// Vulkan version rule in Decide, not a class ban.
inline bool IsWeakMali(const std::string& device) {
  if (device.find("Mali-T") != std::string::npos) return true;
  const int model = MaliModel(device);
  return model == 31 || model == 51 || model == 52;
}

struct Verdict {
  bool crowd_gpu_allowed = true;  // false: the CPU pose and rows carry the crowd (live_crowd.cpp fallback)
  int density_cap = 100;          // the launch crowd starts at most here; the saved slider is untouched
  bool weak_class = false;        // the weak Mali class above (the launcher shows its note for this)
  const char* reason = "";        // one line for the log, naming the rule that fired ("" = nothing fired)
};

// `api_major` / `api_minor`: the Vulkan version the driver in use reports
// (VkPhysicalDeviceProperties.apiVersion in the game; the launcher does not
// know it and passes 0, 0, which skips the old-driver rule there - the
// renderer still applies it). `ram_mb`: total RAM in MB, 0 = unknown.
inline Verdict Decide(const std::string& device, int api_major, int api_minor, uint64_t ram_mb) {
  Verdict v;
  v.weak_class = IsWeakMali(device);
  if (v.weak_class) {
    v.crowd_gpu_allowed = false;
    v.density_cap = kWeakDensityCap;
    v.reason = "weak Mali class: the crowd runs on the CPU and starts at 30%";
  } else if (IsMali(device) && api_major == 1 && api_minor < 2) {
    v.crowd_gpu_allowed = false;
    v.reason = "Mali driver below Vulkan 1.2: the crowd runs on the CPU";
  }
  if (ram_mb != 0 && ram_mb < kLowRamMb) {
    if (v.density_cap > kLowRamDensityCap) {
      v.density_cap = kLowRamDensityCap;
      if (v.reason[0] == '\0') v.reason = "4 GB RAM class or below: the crowd starts at 50% at most";
    }
  }
  return v;
}

// The density a launch starts with: the player's slider, capped. A slider
// already below the cap (RATA TANAH's 0% included) is left exactly as it is.
inline int EffectiveDensity(int slider_density, const Verdict& v) {
  return std::min(std::clamp(slider_density, 0, 100), v.density_cap);
}

// The launcher's line for a weak-class phone on its own driver, shown with
// the driver choices. It offers MaliSX2 where the feed has it, but says
// plainly that the crowd stays on the CPU either way: on the reporting
// phone a custom driver still force-closed, so the driver is not sold as
// the crowd fix. `ind` picks the Indonesian wording, as in driver_feed.h.
inline const char* WeakMaliNote(bool ind) {
  return ind ? "GPU ini termasuk kelas lemah: penonton digambar CPU dan mulai dari 30% supaya tidak "
               "force close. Driver MaliSX2 di bawah tetap boleh dicoba untuk kelancaran umum, tapi "
               "penonton tetap lewat CPU dengan driver apa pun."
             : "This GPU is in the weak class: the crowd is drawn by the CPU and starts at 30% so the "
               "game does not force-close. The MaliSX2 driver below is still worth trying for general "
               "smoothness, but the crowd stays on the CPU with any driver.";
}

}  // namespace wwe2k14::crowd_guard
