// Copyright (c) 2026 UnknuwProjects
// SPDX-License-Identifier: GPL-3.0-or-later
// The Android resolution rows (src/launcher_mobile/resolution_choices.h) and
// the launcher reading them back (src/launcher_mobile/mobile_settings.h).
// The game's GRAPHICS menu offers the same five rows on Android, so a pick
// there can no longer write a 1440P / 4K pair the launcher and the panel do
// not list; a stored pair outside the five reads as the nearest row, with
// the mapping reported, instead of falling back to 720P in silence.
// 0 game runs. The nlohmann shim is enough: Load/Save are not called here.
//   clang++ -std=c++20 -Isrc -Itools/tests/shim tools/tests/android_resolutions_test.cpp -o /tmp/android_resolutions_test
//   pwsh -NoProfile -File tools\tests\android_resolutions_test.ps1
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "launcher_mobile/mobile_settings.h"
#include "launcher_mobile/resolution_choices.h"

using namespace mlauncher;

static int g_fail = 0, g_pass = 0;
static void Check(bool ok, const char* what) {
  if (ok) ++g_pass;
  else ++g_fail, std::printf("FAIL %s\n", what);
}
static void CheckIndex(int resolution, int draw_height, const char* want_name, bool want_mapped, const char* what) {
  bool mapped = false;
  const int i = AndroidResolutionIndex(resolution, draw_height, &mapped);
  char b[192];
  std::snprintf(b, sizeof b, "%s (got %s, mapped %d)", what, kAndroidResolutions[i].name, int(mapped));
  Check(std::strcmp(kAndroidResolutions[i].name, want_name) == 0 && mapped == want_mapped, b);
  // The launcher's own index is the same rule, not a second copy of it.
  bool launcher_mapped = false;
  Check(ResolutionIndex(resolution, draw_height, &launcher_mapped) == i && launcher_mapped == mapped, b);
}

int main() {
  // ---- the five rows Android offers, weakest first, and nothing above 1080P
  Check(kAndroidResolutionCount == 5, "five Android resolution rows");
  const char* names[] = {"360P", "480P", "540P", "720P", "1080P"};
  const int pairs[][2] = {{0, 360}, {0, 480}, {0, 540}, {0, 0}, {1, 1080}};
  for (int i = 0; i < kAndroidResolutionCount; ++i) {
    char b[96];
    std::snprintf(b, sizeof b, "row %d is %s (%d, %d)", i, names[i], pairs[i][0], pairs[i][1]);
    Check(std::strcmp(kAndroidResolutions[i].name, names[i]) == 0 &&
              kAndroidResolutions[i].resolution == pairs[i][0] && kAndroidResolutions[i].draw_height == pairs[i][1],
          b);
    Check(AndroidResolutionSupported(pairs[i][0], pairs[i][1]), b);
  }
  Check(kAndroidDefaultResolution == 3 && std::strcmp(kAndroidResolutions[kAndroidDefaultResolution].name, "720P") == 0,
        "the default row is 720P");
  Check(kResolutions == kAndroidResolutions && kResolutionCount == kAndroidResolutionCount &&
            kDefaultResolution == kAndroidDefaultResolution,
        "the launcher's table is the shared table");
  // The PC rows are not Android rows.
  Check(!AndroidResolutionSupported(1, 0), "1440P (1, 0) is not an Android row");
  Check(!AndroidResolutionSupported(2, 0), "4K (2, 0) is not an Android row");
  Check(!AndroidResolutionSupported(0, 576) && !AndroidResolutionSupported(0, 600) &&
            !AndroidResolutionSupported(0, 648),
        "the PC launcher heights 576 / 600 / 648 are not Android rows");

  // ---- every row reads back as itself, unmapped
  for (int i = 0; i < kAndroidResolutionCount; ++i) CheckIndex(pairs[i][0], pairs[i][1], names[i], false, names[i]);

  // ---- a stored pair outside the five reads as the nearest row, reported
  CheckIndex(1, 0, "1080P", true, "a stored 1440P reads as 1080P, not as the 720P default");
  CheckIndex(2, 0, "1080P", true, "a stored 4K reads as 1080P, not as the 720P default");
  CheckIndex(0, 576, "540P", true, "a stored 576P reads as the nearest row, 540P");
  CheckIndex(0, 648, "720P", true, "a stored 648P reads as the nearest row, 720P");
  CheckIndex(0, 1080, "1080P", true, "a stored (0, 1080) reads as the 1080P row");
  CheckIndex(2, 1080, "1080P", true, "a stored (2, 1080) reads as the 1080P row");
  CheckIndex(0, 900, "720P", true, "a height between two rows keeps the lower one on a tie");
  CheckIndex(7, 0, "1080P", true, "a resolution nobody lists reads as the highest row");
  CheckIndex(-1, 0, "720P", true, "a negative resolution reads as 720P, reported");

  // ---- what the launcher then passes the game for a mapped 1440P / 4K pick:
  // the 1080P row's flags (scale 2, drawn at 1080), never a silent 720p start.
  for (int stored : {1, 2}) {
    Settings s;
    s.resolution = ResolutionIndex(stored, 0);
    const std::vector<std::string> args = GameArgs(s, LaunchContext{});
    bool scale = false, height = false;
    for (const std::string& a : args) {
      if (a == "--resolution_scale=2") scale = true;
      if (a == "--gpu_native_truth_draw_height=1080") height = true;
    }
    char b[96];
    std::snprintf(b, sizeof b, "stored resolution %d launches at 1080P (scale 2, draw height 1080)", stored);
    Check(scale && height, b);
  }

  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
