// The SDK's game log, swept out of the old logs home into the root's logs/ (src\launcher_mobile\logs_sweep.h): the numbering anchor is
// copied verified and its legacy copy then goes, everything older moves, a second sweep is a no-op. Host g++/clang++, no game run.
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>

#include "launcher_mobile/logs_sweep.h"

namespace fs = std::filesystem;
using namespace mlauncher::logs_sweep;
static int g_fail = 0;

static void Put(const fs::path& p, const std::string& text) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
}
static std::string Read(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
static void Check(const char* name, bool ok) {
  std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
  if (!ok) ++g_fail;
}

int main() {
  const fs::path tmp = fs::temp_directory_path() / "logs_sweep_test";
  fs::remove_all(tmp);

  // 1. The names: a game log and its rotated parts carry the run number; anything else is not one.
  Check("wwe2k14_039.log is run 39", GameLogNumber("wwe2k14_039.log") == 39);
  Check("wwe2k14_039.1.log is run 39's part", GameLogNumber("wwe2k14_039.1.log") == 39);
  Check("wwe2k14_038.log is run 38", GameLogNumber("wwe2k14_038.log") == 38);
  Check("launcher.log is not a game log", GameLogNumber("launcher.log") < 0);
  Check("frames_038.csv is not a game log", GameLogNumber("frames_038.csv") < 0);
  Check("wwe2k14_039.txt is not a game log", GameLogNumber("wwe2k14_039.txt") < 0);
  Check("wwe2k14_039.x.log is not a game log", GameLogNumber("wwe2k14_039.x.log") < 0);
  Check("the newest run's log is the anchor", IsAnchor("wwe2k14_039.log", 39));
  Check("the newest run's part is the anchor", IsAnchor("wwe2k14_039.1.log", 39));
  Check("an older run's log is not the anchor", !IsAnchor("wwe2k14_038.log", 39));

  // 2. The sweep: the older log moves, the newest log and its part are copied verified and their legacy
  //    copies removed (the verified copy is the numbering anchor now), other files are untouched (they are
  //    written straight to the new folder, or moved once by the migration).
  const fs::path old_logs = tmp / "old" / "logs", new_logs = tmp / "new" / "logs";
  Put(old_logs / "wwe2k14_038.log", "run 038");
  Put(old_logs / "wwe2k14_039.log", "run 039");
  Put(old_logs / "wwe2k14_039.1.log", "run 039 part");
  Put(old_logs / "frames_038.csv", "frames 038");
  Put(old_logs / "launcher.log", "launcher");
  SweepResult r = SweepGameLogs(old_logs, new_logs);
  Check("one older log moved", r.moved == 1);
  Check("the newest log and its part were copied", r.copied == 2);
  Check("the older log left", !fs::exists(old_logs / "wwe2k14_038.log"));
  Check("the older log arrived", Read(new_logs / "wwe2k14_038.log") == "run 038");
  Check("the newest log's legacy copy goes", !fs::exists(old_logs / "wwe2k14_039.log"));
  Check("the newest log was copied", Read(new_logs / "wwe2k14_039.log") == "run 039");
  Check("the rotated part's legacy copy goes", !fs::exists(old_logs / "wwe2k14_039.1.log"));
  Check("the rotated part was copied", Read(new_logs / "wwe2k14_039.1.log") == "run 039 part");
  Check("the frame table is not swept", Read(old_logs / "frames_038.csv") == "frames 038");
  Check("the frame table did not arrive", !fs::exists(new_logs / "frames_038.csv"));
  Check("the launcher log is not swept", Read(old_logs / "launcher.log") == "launcher");

  // 3. A second sweep is a no-op: the game logs are all over there, and nothing older is left.
  r = SweepGameLogs(old_logs, new_logs);
  Check("a second sweep moves nothing", r.moved == 0 && r.copied == 0 && r.kept == 0);

  // 4. Newer wins: a destination log newer than the source is kept, and the source stays.
  const fs::path old2 = tmp / "old2" / "logs", new2 = tmp / "new2" / "logs";
  Put(old2 / "wwe2k14_037.log", "run 037 old");
  Put(new2 / "wwe2k14_037.log", "run 037 new");
  std::error_code ec;
  fs::last_write_time(new2 / "wwe2k14_037.log", fs::last_write_time(old2 / "wwe2k14_037.log", ec) + std::chrono::seconds(60), ec);
  r = SweepGameLogs(old2, new2);
  Check("a newer destination log is kept", r.kept == 1 && r.moved == 0);
  Check("the kept source stays", Read(old2 / "wwe2k14_037.log") == "run 037 old");
  Check("the kept destination stays", Read(new2 / "wwe2k14_037.log") == "run 037 new");

  // 5. The same folder, and a missing old folder, are no-ops.
  r = SweepGameLogs(new_logs, new_logs);
  Check("the same folder is a no-op", r.moved == 0 && r.copied == 0 && r.kept == 0);
  r = SweepGameLogs(tmp / "gone" / "logs", new_logs);
  Check("a missing old folder is a no-op", r.moved == 0 && r.copied == 0 && r.kept == 0);

  // 6. Session 168 (log rotation): a session already stepped down to _prev, or set aside as
  //    crash_*, in the new folder is not swept back in under its old name.
  const fs::path old3 = tmp / "old3" / "logs", new3 = tmp / "new3" / "logs";
  Put(old3 / "wwe2k14_083.log", "run 083 anchor copy");
  Put(old3 / "wwe2k14_080.log", "run 080 anchor copy");
  Put(new3 / "wwe2k14_083_prev.log", "run 083 as _prev");
  Put(new3 / "crash_080b_wwe2k14_080.log", "run 080 as crash");
  r = SweepGameLogs(old3, new3);
  Check("a rotated session is not swept back", r.moved == 0 && r.copied == 0 && r.kept == 2);
  Check("the _prev session stays the only 083", !fs::exists(new3 / "wwe2k14_083.log") &&
                                                    Read(new3 / "wwe2k14_083_prev.log") == "run 083 as _prev");
  Check("the crash session stays the only 080", !fs::exists(new3 / "wwe2k14_080.log"));

  // 7. A legacy folder holding only game logs disappears with its logs folder once swept.
  const fs::path old4 = tmp / "WWE2K14" / "logs", new4 = tmp / "root" / "logs";
  Put(old4 / "wwe2k14_001.log", "run 001");
  Put(old4 / "wwe2k14_002.log", "run 002");
  r = SweepGameLogs(old4, new4);
  Check("the anchor-only legacy folder is swept", r.moved == 1 && r.copied == 1);
  Check("both logs arrived", Read(new4 / "wwe2k14_001.log") == "run 001" &&
                                 Read(new4 / "wwe2k14_002.log") == "run 002");
  Check("the legacy folder is gone", !fs::exists(tmp / "WWE2K14"));

  std::printf(g_fail ? "FAILED %d\n" : "all passed\n", g_fail);
  return g_fail ? 1 : 0;
}
