// Session 168 (log rotation): the logs folder keeps the current session, the previous one (_prev)
// and the newest three abnormal ones (crash_*); everything older goes, and nothing else in the
// folder is touched. Host g++/clang++, no game run.
#include <chrono>
#include <cstdio>
#include <fstream>
#include <set>
#include <string>

#include "launcher_mobile/log_rotation.h"

namespace fs = std::filesystem;
using namespace mlauncher::log_rotation;
static int g_fail = 0;
static int g_tick = 0;  // planted files get rising times: the session order the scan reads

static void Put(const fs::path& p, const std::string& text) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
  std::error_code ec;
  const auto t = fs::file_time_type::clock::now() + std::chrono::seconds(++g_tick * 60);
  fs::last_write_time(p, t, ec);
}
static std::set<std::string> Names(const fs::path& dir) {
  std::set<std::string> out;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(dir, ec)) out.insert(e.path().filename().string());
  return out;
}
static void Check(const char* name, bool ok) {
  std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
  if (!ok) ++g_fail;
}
static void CheckNames(const char* name, const fs::path& dir, const std::set<std::string>& want) {
  const std::set<std::string> got = Names(dir);
  if (got != want) {
    std::printf("  got:");
    for (const std::string& n : got) std::printf(" %s", n.c_str());
    std::printf("\n  want:");
    for (const std::string& n : want) std::printf(" %s", n.c_str());
    std::printf("\n");
  }
  Check(name, got == want);
}
// One planted session: the log, a rotated part, both tables, the flight dump and the probe
// files a session can leave (S170: they rotate with the session).
static void Session(const fs::path& logs, int n) {
  char num[8];
  std::snprintf(num, sizeof num, "%03d", n);
  Put(logs / ("wwe2k14_" + std::string(num) + ".log"), "log");
  Put(logs / ("wwe2k14_" + std::string(num) + ".1.log"), "part");
  Put(logs / ("frames_" + std::string(num) + ".csv"), "frames");
  Put(logs / ("mem_" + std::string(num) + ".csv"), "mem");
  Put(logs / ("flight_" + std::string(num) + ".txt"), "flight");
  Put(logs / ("timeline_" + std::string(num) + ".csv"), "timeline");
  Put(logs / ("anatomy_" + std::string(num) + "_3.csv"), "anatomy");
  Put(logs / ("barrier_" + std::string(num) + ".csv"), "barrier");
  Put(logs / ("perf_report_" + std::string(num) + ".txt"), "perf");
  Put(logs / ("stacks_" + std::string(num) + ".txt"), "stacks");
  Put(logs / ("events_" + std::string(num) + ".jsonl"), "events");
  Put(logs / ("scenario_" + std::string(num) + "_01_MENU_M.bin"), "scenario");
  Put(logs / ("snap_" + std::string(num) + "_menu_D.bin"), "snap");
}

int main() {
  const fs::path tmp = fs::temp_directory_path() / "log_rotation_test";
  fs::remove_all(tmp);

  // 1. The migration fold: ten old sessions and four crash sessions become current + _prev + the
  //    newest three crash sessions. The files that are not sessions stay exactly as they are.
  const fs::path logs = tmp / "logs";
  for (int n = 74; n <= 83; ++n) Session(logs, n);
  for (int n = 60; n <= 63; ++n) {  // crash sessions from before, oldest first
    char num[8];
    std::snprintf(num, sizeof num, "%03d", n);
    Put(logs / ("crash_" + std::string(num) + "_wwe2k14_" + num + ".log"), "crash");
    Put(logs / ("crash_" + std::string(num) + "_frames_" + num + ".csv"), "crash frames");
  }
  for (const char* other : {"startup.txt", "launcher.log", "run_history.txt", "touch_editor.txt",
                            "last_game_exit.txt", "touch_layout.txt", "launcher_settings.json",
                            // Probe-shaped names that are not session files stay put.
                            "timeline_diag_arm1.csv", "snap_notes.bin", "events_notes.jsonl"})
    Put(logs / other, "keep");
  fs::create_directories(logs / "share");
  Put(logs / "share" / "wwe2k14_report_083.zip", "zip");
  const Result pruned = PruneBacklog(logs);
  Check("the fold demotes the second-newest session", pruned.demoted == 1);
  Check("the fold deletes eight old sessions and the oldest crash", pruned.sessions_deleted == 9);
  CheckNames("the fold leaves current + _prev + three crash + the rest", logs,
             {"wwe2k14_083.log", "wwe2k14_083.1.log", "frames_083.csv", "mem_083.csv", "flight_083.txt",
              "timeline_083.csv", "anatomy_083_3.csv", "barrier_083.csv", "perf_report_083.txt",
              "stacks_083.txt", "events_083.jsonl", "scenario_083_01_MENU_M.bin", "snap_083_menu_D.bin",
              "wwe2k14_082_prev.log", "wwe2k14_082.1_prev.log", "frames_082_prev.csv", "mem_082_prev.csv",
              "flight_082_prev.txt", "timeline_082_prev.csv", "anatomy_082_3_prev.csv",
              "barrier_082_prev.csv", "perf_report_082_prev.txt", "stacks_082_prev.txt",
              "events_082_prev.jsonl", "scenario_082_01_MENU_M_prev.bin", "snap_082_menu_D_prev.bin",
              "crash_061_wwe2k14_061.log", "crash_061_frames_061.csv",
              "crash_062_wwe2k14_062.log", "crash_062_frames_062.csv", "crash_063_wwe2k14_063.log",
              "crash_063_frames_063.csv", "startup.txt", "launcher.log", "run_history.txt", "touch_editor.txt",
              "last_game_exit.txt", "touch_layout.txt", "launcher_settings.json",
              "timeline_diag_arm1.csv", "snap_notes.bin", "events_notes.jsonl", "share"});
  Check("the share zip inside share/ is untouched", fs::exists(logs / "share" / "wwe2k14_report_083.zip"));

  // 2. A clean new session: the current steps down to _prev and the old _prev goes.
  const Result clean = RotateForNewSession(logs, End::kClean);
  Check("a clean rotation demotes one session", clean.demoted == 1 && clean.crash_kept == 0);
  Check("the old _prev is gone", !fs::exists(logs / "wwe2k14_082_prev.log"));
  Check("the current session is _prev now", fs::exists(logs / "wwe2k14_083_prev.log") &&
                                                 fs::exists(logs / "frames_083_prev.csv") &&
                                                 fs::exists(logs / "mem_083_prev.csv"));
  Check("no current session is left behind", !fs::exists(logs / "wwe2k14_083.log"));

  // 3. The next session ends abnormally: it is set aside as crash_*, _prev stays, and the crash cap
  //    drops the oldest crash session. (The numbering restarted, so this session is 001 again.)
  Session(logs, 1);
  const Result crash = RotateForNewSession(logs, End::kAbnormal);
  Check("an abnormal rotation keeps the session as crash_*", crash.crash_kept == 1 && crash.demoted == 0);
  Check("the crash session carries its tables", fs::exists(logs / "crash_001_wwe2k14_001.log") &&
                                                    fs::exists(logs / "crash_001_frames_001.csv") &&
                                                    fs::exists(logs / "crash_001_mem_001.csv"));
  Check("the crash session carries its probe files", fs::exists(logs / "crash_001_timeline_001.csv") &&
                                                         fs::exists(logs / "crash_001_scenario_001_01_MENU_M.bin"));
  Check("_prev survives a crash rotation", fs::exists(logs / "wwe2k14_083_prev.log"));
  Check("the crash cap drops the oldest crash session", !fs::exists(logs / "crash_061_wwe2k14_061.log") &&
                                                            fs::exists(logs / "crash_062_wwe2k14_062.log"));

  // 4. A repeated number crashing again grows a letter instead of overwriting the first crash.
  Session(logs, 1);
  RotateForNewSession(logs, End::kAbnormal);
  Check("a second crash_001 becomes crash_001b", fs::exists(logs / "crash_001_wwe2k14_001.log") &&
                                                     fs::exists(logs / "crash_001b_wwe2k14_001.log"));

  // 5. A precompile run is deleted, _prev stays; an unknown ending demotes like a clean one.
  Session(logs, 2);
  const Result pre = RotateForNewSession(logs, End::kNotAPlayer);
  Check("a precompile session is deleted, not demoted", pre.demoted == 0 && !fs::exists(logs / "wwe2k14_002.log") &&
                                                            !fs::exists(logs / "timeline_002.csv") &&
                                                            fs::exists(logs / "wwe2k14_083_prev.log"));
  Session(logs, 3);
  const Result unknown = RotateForNewSession(logs, End::kUnknown);
  Check("an unknown ending demotes to _prev", unknown.demoted == 1 && fs::exists(logs / "wwe2k14_003_prev.log") &&
                                                  !fs::exists(logs / "wwe2k14_083_prev.log"));

  // 6. The report zip's extra files: _prev and each crash session, log + oldest part + tables.
  std::set<std::string> extra;
  for (const fs::path& p : PrevAndCrashFiles(logs)) extra.insert(p.filename().string());
  Check("the zip extras hold _prev with its part and tables",
        extra.count("wwe2k14_003_prev.log") && extra.count("wwe2k14_003.1_prev.log") &&
            extra.count("frames_003_prev.csv") && extra.count("mem_003_prev.csv") &&
            extra.count("flight_003_prev.txt"));
  Check("the zip extras hold the crash sessions", extra.count("crash_001b_wwe2k14_001.log") &&
                                                      extra.count("crash_001_wwe2k14_001.log"));

  // 7. Empty and missing folders are no-ops, and a second fold changes nothing.
  const fs::path empty = tmp / "empty";
  fs::create_directories(empty);
  Check("an empty folder folds to nothing", PruneBacklog(empty).sessions_deleted == 0);
  Check("a missing folder rotates to nothing", RotateForNewSession(tmp / "gone", End::kClean).demoted == 0);
  const std::set<std::string> before = Names(logs);
  PruneBacklog(logs);
  Check("a second fold is a no-op", Names(logs) == before);

  std::printf(g_fail ? "FAILED %d\n" : "all passed\n", g_fail);
  return g_fail ? 1 : 0;
}
