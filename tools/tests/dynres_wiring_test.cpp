// v0.6.2 (dynamic resolution restored): the wiring end to end at host level — the launcher's
// dynamic_res setting -> the --wwe2k14_dynamic_res flag -> the game cvar -> the controller's Start()
// and the thermal OnThermal path and the battery OnBatteryTemp path (Session 112). Built like dynres_test.cpp (run_dynres_test.ps1): the real
// src/dynamic_res.h and src/android_thermal.h against small shims of rex/cvar.h and rex/logging.h
// (tools/tests/shim/rex/), plus the real src/launcher_mobile/mobile_settings.h against a small shim
// of nlohmann/json (tools/tests/shim/nlohmann/; the SDK's header is not on this host and the test
// never calls Load/Save, so the shim only has to compile). No game run.
//
//   g++ -std=c++20 -Wall -Wextra -I tools/tests/shim tools/tests/dynres_wiring_test.cpp -o /tmp/dynres_wiring_test
//   /tmp/dynres_wiring_test
// On Windows: pwsh -File tools\tests\dynres_wiring_test.ps1 (the SDK's real json, like ladder_test).
#define _CRT_SECURE_NO_WARNINGS
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "../../../src/dynamic_res.h"
#include "../../../src/android_thermal.h"
#include "../../../src/launcher_mobile/mobile_settings.h"

static int g_fail = 0;
#define CHECK(cond, what)                                                     \
  do {                                                                        \
    if (!(cond)) {                                                            \
      std::printf("FAIL: %s\n", what);                                       \
      ++g_fail;                                                               \
    } else {                                                                  \
      std::printf("PASS: %s\n", what);                                       \
    }                                                                         \
  } while (0)

// The SDK applies --name=value command-line flags to same-named cvars at startup: that is how the
// launcher's --wwe2k14_android_thermal=true reaches the game (the user's run-020 log prints
// "[pace] switches: ... wwe2k14_android_thermal=true ..."). The shim's cvar store has no parser,
// so the test applies the flags the same way, by name, for the names it exercises.
static void ApplyFlag(const std::string& flag) {
  const std::string prefix = "--wwe2k14_dynamic_res=";
  if (flag.rfind(prefix, 0) == 0) cvar_wwe2k14_dynamic_res = (flag.substr(prefix.size()) == "true");
}

static void Fresh() {
  wwe2k14::dynres::g_controller = wwe2k14::dynres::Controller();
  rex::cvar::SetFlagByName("gpu_native", "2");
  rex::cvar::SetFlagByName("gpu_native_truth", "true");
  rex::cvar::SetFlagByName("resolution_scale", "1");
  rex::cvar::SetFlagByName("gpu_native_truth_draw_height", "480");
  rex::cvar::SetFlagByName("wwe2k14_d3d_owned", "");
  cvar_wwe2k14_dynamic_res = false;
  cvar_wwe2k14_dynamic_res_min_percent = 60;
  cvar_wwe2k14_dynamic_res_owned = true;
  cvar_wwe2k14_dynamic_res_target_ms = 0.0;
  cvar_wwe2k14_dynamic_res_battery_temp_c = 42;
  wwe2k14::g_frame_word = 60;
  test_log::Clear();
}

// The draw height the controller is driving (480 = the chosen LOW row here; 0 = full size).
static int Rows() {
  const int n = std::atoi(rex::cvar::GetFlagByName("gpu_native_truth_draw_height").c_str());
  return n == 0 ? 480 : n;
}

static void Feed(double seconds, double ms) {
  for (double t = 0; t < seconds * 1000.0; t += ms) wwe2k14::dynres::g_controller.OnFrame(ms);
}
static void FeedG(double seconds, double ms, double gpu, double cpu) {
  for (double t = 0; t < seconds * 1000.0; t += ms) wwe2k14::dynres::g_controller.OnFrame(ms, gpu, cpu);
}

static bool HasFlag(const std::vector<std::string>& args, const std::string& flag) {
  return std::find(args.begin(), args.end(), flag) != args.end();
}
static bool HasDynresFlag(const std::vector<std::string>& args) {
  for (const std::string& a : args)
    if (a.rfind("--wwe2k14_dynamic_res", 0) == 0) return true;
  return false;
}

int main() {
  mlauncher::LaunchContext c;
  c.screen_w = 2400;
  c.screen_h = 1080;

  // 1. The launcher setting on (the default) emits the flag.
  {
    mlauncher::Settings s;  // dynamic_res = true by default
    const std::vector<std::string> args = mlauncher::GameArgs(s, c);
    CHECK(HasFlag(args, "--wwe2k14_dynamic_res=true"), "setting on -> --wwe2k14_dynamic_res=true in GameArgs");
    // 3 (tied to 1). The emitted flag, applied the way the SDK applies flags, sets the cvar.
    ApplyFlag("--wwe2k14_dynamic_res=true");
    CHECK(REXCVAR_GET(wwe2k14_dynamic_res), "flag --wwe2k14_dynamic_res=true -> cvar true");
  }

  // 2. The launcher setting off emits no flag at all.
  {
    mlauncher::Settings s;
    s.dynamic_res = false;
    const std::vector<std::string> args = mlauncher::GameArgs(s, c);
    CHECK(!HasDynresFlag(args), "setting off -> no --wwe2k14_dynamic_res flag in GameArgs");
  }

  // 3b. No flag applied: the cvar stays at its default (false).
  {
    Fresh();
    CHECK(!REXCVAR_GET(wwe2k14_dynamic_res), "no flag applied -> cvar false (the shard's default)");
  }

  // 4. Cvar on: Start() runs and a late stretch steps the picture down (480 -> 432).
  {
    Fresh();
    cvar_wwe2k14_dynamic_res = true;
    Feed(3.0, 20.0);
    CHECK(test_log::Contains("[dynres] on"), "cvar on -> Start() runs ([dynres] on logged)");
    CHECK(test_log::Contains("480 rows"), "Start() reads the chosen 480 rows");
    CHECK(Rows() == 432, "cvar on -> 20 ms frames step down 480 -> 432 (90%)");
  }

  // 5. Cvar off: Start() never runs — the user's exact symptom (draw_rows stuck at 480), and the
  // pre-fix behaviour for every user, since the flag was never sent. The negative control for the wiring.
  {
    Fresh();
    Feed(3.0, 20.0);
    CHECK(!test_log::Contains("[dynres]"), "cvar off -> no [dynres] line at all (Start never runs)");
    CHECK(Rows() == 480, "cvar off -> 20 ms frames leave draw_rows at 480");
  }

  // 6. Thermal, switch off: OnThermal does nothing, and the Judge gate's condition reads false, so
  // the call site in android_thermal.h skips the call too. (The full Judge path needs Android:
  // Tick() only runs there, so the phone run must confirm no "[dynres] phone hot" lines when off.)
  {
    Fresh();
    wwe2k14::dynres::g_controller.OnThermal(true, 0.95f);
    CHECK(!test_log::Contains("[dynres]"), "switch off -> OnThermal logs nothing, changes nothing");
    CHECK(!REXCVAR_GET(wwe2k14_dynamic_res), "switch off -> the Judge gate condition reads false");
    Feed(3.0, 20.0);
    CHECK(Rows() == 480, "switch off -> the unheard heat leaves draw_rows at 480");
  }

  // 7. Thermal, switch on: OnThermal is heard, but heat alone never steps (Session 95).
  {
    Fresh();
    cvar_wwe2k14_dynamic_res = true;
    wwe2k14::dynres::g_controller.OnThermal(true, 0.95f);
    CHECK(test_log::Contains("[dynres] phone hot"), "switch on -> OnThermal logs phone hot");
    FeedG(40.0, 16.7, 8.0, 3.0);
    CHECK(Rows() == 480, "switch on, hot, on-time frames, 40 s -> heat alone never steps");
  }

  // 8. Thermal, switch on, GPU-bound: the late stretch steps down (the user's case: 24-54 ms GPU).
  {
    Fresh();
    cvar_wwe2k14_dynamic_res = true;
    wwe2k14::dynres::g_controller.OnThermal(true, 0.95f);
    FeedG(3.0, 20.0, 15.0, 3.0);
    CHECK(Rows() == 432, "switch on, hot, GPU-bound frames -> steps down 480 -> 432");
  }

  // 9-11. The live flip (the in-game panel's toggle, ingame_panel.h ApplyDynamicResLive): the switch
  // moves mid-run, and the picture follows it at once, no restart. The test flips the cvar the way the
  // SDK's flag store does on the device: there the panel's SetFlagByName("wwe2k14_dynamic_res", ...) reaches
  // the same cvar the controller reads every frame (the texture filter's live path works the same way);
  // this host shim holds the cvar apart from the flag map, so the flip is written to the cvar directly,
  // as ApplyFlag does for the startup flags.
  // 9. Off mid-run gives the full rows back at once, instead of staying stepped down with nothing left
  // to step it back up.
  {
    Fresh();
    cvar_wwe2k14_dynamic_res = true;
    Feed(3.0, 20.0);
    CHECK(Rows() == 432, "live flip: stepped down 480 -> 432 first");
    cvar_wwe2k14_dynamic_res = false;
    Feed(2.0, 20.0);
    CHECK(Rows() == 480, "live flip off -> the full 480 rows come back at once");
  }

  // 10. On mid-run starts stepping: off at launch, the late frames step nothing until the switch flips on.
  {
    Fresh();
    Feed(3.0, 20.0);
    CHECK(Rows() == 480, "live flip: off at launch, late frames step nothing");
    cvar_wwe2k14_dynamic_res = true;
    Feed(3.0, 20.0);
    CHECK(Rows() == 432, "live flip on -> Start() runs and the late frames step down 480 -> 432");
  }

  // 11. Off then on again: the step comes back, and flipping on resumes stepping (no stale 30 s hold
  // from the step down's check: the off-transition clears it with the step).
  {
    Fresh();
    cvar_wwe2k14_dynamic_res = true;
    Feed(3.0, 20.0);
    CHECK(Rows() == 432, "live flip: stepped down first");
    cvar_wwe2k14_dynamic_res = false;
    Feed(1.0, 20.0);
    CHECK(Rows() == 480, "live flip: off gives the full rows back");
    cvar_wwe2k14_dynamic_res = true;
    Feed(3.0, 20.0);
    CHECK(Rows() == 432, "live flip: on again steps down 480 -> 432");
  }

  // 12. Battery, switch on, at the limit: one step down even with the frames on time (Session 112) —
  // the heat step sheds GPU work, so it is not judged by the frame-speed check that would undo a step
  // the frames cannot get faster than.
  {
    Fresh();
    cvar_wwe2k14_dynamic_res = true;
    wwe2k14::dynres::g_controller.OnBatteryTemp(42.0f);
    CHECK(test_log::Contains("battery 42.0 C at or above 42 C"), "battery at the limit -> the heat step is logged");
    FeedG(3.0, 16.7, 8.0, 3.0);
    CHECK(Rows() == 432, "battery at the limit, on-time frames -> one step down 480 -> 432");
  }

  // 13. Battery, still hot: one step per episode, and no probe back up while hot — twelve seconds of
  // on-time frames (past the 10 s probe wait) leave the picture stepped down.
  {
    Fresh();
    cvar_wwe2k14_dynamic_res = true;
    wwe2k14::dynres::g_controller.OnBatteryTemp(42.0f);
    FeedG(12.0, 16.7, 8.0, 3.0);
    CHECK(Rows() == 432, "battery still hot, 12 s on-time frames -> still one step down, no probe up");
  }

  // 14. Battery, cooled: below the limit minus 2 C the heat step is released and the probe-up path
  // puts the full rows back.
  {
    Fresh();
    cvar_wwe2k14_dynamic_res = true;
    wwe2k14::dynres::g_controller.OnBatteryTemp(42.0f);
    FeedG(3.0, 16.7, 8.0, 3.0);
    CHECK(Rows() == 432, "battery hot -> stepped down first");
    wwe2k14::dynres::g_controller.OnBatteryTemp(39.0f);
    CHECK(test_log::Contains("battery 39.0 C below 40 C"), "battery cooled -> the release is logged");
    FeedG(12.0, 16.7, 8.0, 3.0);
    CHECK(Rows() == 480, "battery cooled, on-time frames -> the probe-up restores the full 480 rows");
  }

  // 15. Battery, just under the limit: 41.9 C steps nothing.
  {
    Fresh();
    cvar_wwe2k14_dynamic_res = true;
    wwe2k14::dynres::g_controller.OnBatteryTemp(41.9f);
    CHECK(!test_log::Contains("at or above"), "battery 41.9 C -> no heat step is logged");
    FeedG(3.0, 16.7, 8.0, 3.0);
    CHECK(Rows() == 480, "battery 41.9 C -> on-time frames leave draw_rows at 480");
  }

  // 16. Battery, hysteresis: 41 C is still hot (the cool line is 40 C) — twelve on-time seconds leave
  // the picture stepped down; only below 40 C does the release log.
  {
    Fresh();
    cvar_wwe2k14_dynamic_res = true;
    wwe2k14::dynres::g_controller.OnBatteryTemp(42.0f);
    FeedG(3.0, 16.7, 8.0, 3.0);
    CHECK(Rows() == 432, "battery hot -> stepped down first");
    wwe2k14::dynres::g_controller.OnBatteryTemp(41.0f);
    CHECK(!test_log::Contains("below 40 C"), "battery 41 C -> still hot, no release is logged");
    FeedG(12.0, 16.7, 8.0, 3.0);
    CHECK(Rows() == 432, "battery 41 C, 12 s on-time frames -> still stepped down");
    wwe2k14::dynres::g_controller.OnBatteryTemp(39.9f);
    CHECK(test_log::Contains("below 40 C"), "battery 39.9 C -> the release is logged");
  }

  // 17. Battery, no reading: OnBatteryTemp is never called, so nothing changes — the fail-safe for a
  // phone that never reports a temperature.
  {
    Fresh();
    cvar_wwe2k14_dynamic_res = true;
    FeedG(3.0, 16.7, 8.0, 3.0);
    CHECK(!test_log::Contains("battery"), "no battery reading -> no battery line at all");
    CHECK(Rows() == 480, "no battery reading -> on-time frames leave draw_rows at 480");
  }

  // 18. Battery, switch off: OnBatteryTemp does nothing, like OnThermal (case 6).
  {
    Fresh();
    wwe2k14::dynres::g_controller.OnBatteryTemp(45.0f);
    CHECK(!test_log::Contains("[dynres]"), "switch off -> OnBatteryTemp logs nothing, changes nothing");
    FeedG(3.0, 20.0, 15.0, 3.0);
    CHECK(Rows() == 480, "switch off -> the unheard battery heat leaves draw_rows at 480");
  }

  // 19. The launcher setting: a non-default limit is passed as a flag; the default (42) is not sent
  // (the cvar's default already is 42), and off sends nothing at all.
  {
    mlauncher::Settings s;
    s.battery_temp_limit_c = 45;
    const std::vector<std::string> args = mlauncher::GameArgs(s, c);
    CHECK(HasFlag(args, "--wwe2k14_dynamic_res_battery_temp_c=45"),
          "limit 45 -> --wwe2k14_dynamic_res_battery_temp_c=45 in GameArgs");
    mlauncher::Settings d;  // the default limit (42) is not sent
    const std::vector<std::string> dargs = mlauncher::GameArgs(d, c);
    CHECK(!HasFlag(dargs, "--wwe2k14_dynamic_res_battery_temp_c=42"), "limit 42 (default) -> no flag in GameArgs");
    mlauncher::Settings o;
    o.dynamic_res = false;
    o.battery_temp_limit_c = 45;
    const std::vector<std::string> oargs = mlauncher::GameArgs(o, c);
    CHECK(!HasDynresFlag(oargs), "dynamic_res off, limit 45 -> no --wwe2k14_dynamic_res flag in GameArgs");
  }

  std::printf(g_fail ? "%d FAILED\n" : "all passed\n", g_fail);
  return g_fail ? 1 : 0;
}
