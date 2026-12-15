// Copyright (c) 2026 UnknuwProjects
// SPDX-License-Identifier: GPL-3.0-or-later
// S172: the crowd guard (src/crowd_gpu_guard.h) - which phones may dispatch
// the crowd compute, and how much crowd a weak phone starts with.
// Fixtures are the phones in the report and the proven phone, plus the
// planted twins around each line: the same GPU with a current driver, the
// same RAM one class up, a slider already below the cap. 0 game runs.
//   pwsh -NoProfile -File tools\tests\crowd_gpu_guard_test.ps1
#include <cstdio>
#include <cstring>
#include <string>

#include "crowd_gpu_guard.h"

using namespace wwe2k14::crowd_guard;

static int g_fail = 0, g_pass = 0;
static void Check(bool ok, const char* what) {
  if (ok) ++g_pass;
  else ++g_fail, std::printf("FAIL %s\n", what);
}

static void CheckVerdict(const char* device, int api_major, int api_minor, uint64_t ram_mb, bool want_gpu,
                         int want_cap, const char* what) {
  const Verdict v = Decide(device, api_major, api_minor, ram_mb);
  char b[256];
  std::snprintf(b, sizeof b, "%s (got gpu %d cap %d weak %d: %s)", what, int(v.crowd_gpu_allowed),
                v.density_cap, int(v.weak_class), v.reason);
  Check(v.crowd_gpu_allowed == want_gpu && v.density_cap == want_cap, b);
}

int main() {
  // The reporting phone: Infinix X689D, Mali-G52 MC2. The compute is off
  // and the crowd starts at 30% - on its own driver (Vulkan 1.1 / 1.2) and
  // with a custom driver reporting a current Vulkan alike, because the
  // reporter still force-closed with a driver picked.
  CheckVerdict("Mali-G52 MC2", 1, 1, 3800, false, 30, "G52 MC2, stock Vulkan 1.1, 4 GB class");
  CheckVerdict("Mali-G52 MC2", 1, 2, 3800, false, 30, "G52 MC2, stock Vulkan 1.2, 4 GB class");
  CheckVerdict("Mali-G52 MC2", 1, 3, 3800, false, 30, "G52 MC2, custom driver Vulkan 1.3: still guarded");
  CheckVerdict("Mali-G52 MC2", 0, 0, 0, false, 30, "G52 MC2 as the launcher sees it (no Vulkan, no RAM reading)");
  // The rest of the weak class, and the names as drivers spell them.
  CheckVerdict("Mali-G31", 1, 1, 2900, false, 30, "G31");
  CheckVerdict("Mali-G51 MC2", 1, 1, 3800, false, 30, "G51 MC2");
  CheckVerdict("Mali-T880", 1, 0, 2900, false, 30, "Mali-T880");
  Check(IsWeakMali("Mali-G52") && IsWeakMali("Mali-G52-MC2") && !IsWeakMali("Mali-G57 MC2") &&
            !IsWeakMali("Mali-G68 MC4") && !IsWeakMali("Adreno (TM) 619"),
        "weak class is G31/G51/G52 and Mali-T only");

  // The proven phone must not move: Mali-G68 MC4 with MaliSX2 (Vulkan 1.3),
  // full crowd, compute on. Its stock driver at Vulkan 1.2 or above is
  // left alone too; only an old stock driver below 1.2 falls back, and
  // then the density is not capped by the compute rule.
  CheckVerdict("Mali-G68 MC4", 1, 3, 7600, true, 100, "G68 MC4 + MaliSX2: unchanged");
  CheckVerdict("Mali-G68 MC4", 1, 2, 7600, true, 100, "G68 MC4, stock Vulkan 1.2: unchanged");
  CheckVerdict("Mali-G68 MC4", 1, 1, 7600, false, 100, "G68 MC4, old stock Vulkan 1.1: CPU crowd, density kept");
  CheckVerdict("Mali-G57 MC2", 1, 3, 5600, true, 100, "G57 MC2, current driver: unchanged");
  CheckVerdict("Mali-G57 MC2", 1, 1, 5600, false, 100, "G57 MC2, old stock Vulkan 1.1: CPU crowd");
  CheckVerdict("Immortalis-G715 MC11", 1, 3, 7600, true, 100, "Immortalis-G715: unchanged");

  // Other families: the guard has no evidence against them, so only the
  // RAM cap can touch them, never the compute.
  CheckVerdict("Adreno (TM) 619", 1, 1, 7600, true, 100, "Adreno 619, Vulkan 1.1: unchanged");
  CheckVerdict("Xclipse 920", 1, 2, 7600, true, 100, "Xclipse 920: unchanged");
  CheckVerdict("", 0, 0, 0, true, 100, "unknown GPU, unknown RAM: unchanged");

  // RAM: the 4 GB class (MemTotal under 4096 MB) starts at 50% at most,
  // whatever the GPU; the 6 GB class and an unknown reading do not cap.
  CheckVerdict("Adreno (TM) 619", 1, 2, 3800, true, 50, "Adreno, 4 GB class: density capped, compute kept");
  CheckVerdict("Mali-G68 MC4", 1, 3, 4095, true, 50, "just under the RAM line");
  CheckVerdict("Mali-G68 MC4", 1, 3, 4096, true, 100, "on the RAM line: no cap");
  CheckVerdict("Mali-G68 MC4", 1, 3, 5600, true, 100, "6 GB class: no cap");
  CheckVerdict("Mali-G52 MC2", 1, 2, 7600, false, 30, "weak class with plenty of RAM: the 30% cap still applies");

  // The launch density: the slider capped, never raised, RATA TANAH's 0%
  // and any slider below the cap left exactly as picked.
  const Verdict weak = Decide("Mali-G52 MC2", 1, 2, 3800);
  Check(EffectiveDensity(100, weak) == 30, "STANDARD 100% starts at 30% on the weak class");
  Check(EffectiveDensity(50, weak) == 30, "LOW 50% starts at 30% on the weak class");
  Check(EffectiveDensity(20, weak) == 20, "a slider below the cap is left alone");
  Check(EffectiveDensity(0, weak) == 0, "RATA TANAH 0% is left alone");
  const Verdict proven = Decide("Mali-G68 MC4", 1, 3, 7600);
  Check(EffectiveDensity(100, proven) == 100, "the proven phone keeps its 100%");

  // Every guarded verdict names its rule for the log; an untouched phone
  // says nothing. The launcher note exists in both languages and does not
  // promise the driver as the crowd fix.
  Check(weak.reason[0] != '\0' && proven.reason[0] == '\0', "guarded verdicts carry a reason, clean ones do not");
  Check(std::strstr(WeakMaliNote(false), "MaliSX2") != nullptr &&
            std::strstr(WeakMaliNote(true), "MaliSX2") != nullptr,
        "the weak-class note names MaliSX2 in both languages");

  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
