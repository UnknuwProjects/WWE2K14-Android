#pragma once
// Session 168 (log rotation): the logs folder held every session since install (223 files, 164 MB on the
// test phone, sessions 001-083) and the report zip grew with it. The folder now keeps a fixed shape:
//
//   the current session   wwe2k14_NNN.log (+ its rotated parts wwe2k14_NNN.P.log), frames_NNN.csv,
//                         mem_NNN.csv, flight_NNN.txt - the SDK names the log, the tables follow it.
//                         The probe files a session can also leave (timeline_NNN.csv,
//                         anatomy_NNN_<n>.csv, barrier_NNN.csv, perf_report_NNN.txt,
//                         stacks_NNN.txt, events_NNN.jsonl, scenario_NNN_*.bin, snap_NNN_*.bin)
//                         are session files too (S170): they rotate with their session instead
//                         of piling up once a probe flag has been on. They stay out of the
//                         report zip (PrevAndCrashFiles), which carries the log and tables only.
//   the previous session  the same names with _prev before the extension (wwe2k14_NNN_prev.log, ...)
//   abnormal sessions     crash_NNN_<name> for a session that did not end cleanly (a crash, a force
//                         stop, a low-memory kill: ladder::Classify reads the exit markers), the
//                         newest three kept, older ones deleted
//
// RotateForNewSession runs in Play(), just before the game starts: the current session steps down to
// _prev (the old _prev is deleted), or aside to crash_* when it ended abnormally (the old _prev then
// stays: it is still the last clean session). A shader-precompile run is not a player session: its log
// is deleted and _prev stays. PruneBacklog runs once at the launcher's start (after the old-logs sweep,
// the ladder and the diagnostic resume have read what they need) and folds a folder from before this
// scheme into the same shape: the newest session stays current, the second becomes _prev, the rest go.
// Only the session files above are ever touched - saves, the touch layout, settings and drivers live
// outside logs/, and every other file in logs/ (startup.txt, launcher.log, run_history.txt,
// touch_editor.txt, the share zips) is left exactly as it is.
//
// One consequence, by design: renaming the newest numbered log away restarts the SDK's sequential
// numbering (NextSequentialLogPath scans for wwe2k14_NNN.log), so session numbers repeat instead of
// climbing forever. Everything that read the number as a unique run id was checked: the ladder keys a
// run by number and start-up stamp, the share zip picks the newest log by time, and the diagnostic
// resume picks its arm's log by time window. Pure C++ (no SDL, no ImGui) so the PC test
// (tools\tests\log_rotation_test.cpp) runs it on planted folders.
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace mlauncher::log_rotation {

namespace fs = std::filesystem;

inline constexpr size_t kCrashSessionsKept = 3;

// How the current session ended, from ladder::Classify at Play() time.
enum class End {
  kClean,       // the quit marker is there: step down to _prev
  kAbnormal,    // no clean ending (crash, force stop, low memory, ANR): keep aside as crash_*
  kNotAPlayer,  // a precompile / diagnostic / tron run: delete, _prev stays the last player session
  kUnknown,     // no evidence either way (no start-up record): step down to _prev, never crash_*
};

struct Result {
  int demoted = 0;          // sessions stepped down to _prev
  int crash_kept = 0;       // sessions set aside as crash_*
  int sessions_deleted = 0;
  int files_deleted = 0;
  uint64_t bytes_freed = 0;
};

namespace detail {

enum class Kind { kCurrent, kPrev, kCrash };

struct SessionFile {
  fs::path path;
  std::string name;     // the file name as found
  std::string base;     // the current-session name (crash_083_frames_083.csv -> frames_083.csv)
  int number = -1;      // the session number in the name
  Kind kind = Kind::kCurrent;
  std::string group;    // files of one session share it: "083", "083_prev", "crash_083", "crash_083b"
  fs::file_time_type mtime{};
  uint64_t size = 0;
};

inline bool AllDigits(const std::string& s) {
  return !s.empty() && s.find_first_not_of("0123456789") == std::string::npos;
}

// The session number in a current-session name, or -1 when the name is not a session file:
// wwe2k14_NNN.log, wwe2k14_NNN.P.log (a rotated part), frames_NNN.csv, mem_NNN.csv, flight_NNN.txt,
// and the probe files of the header comment (S170). A shape's tail says what may follow the
// number: nothing, a rotated part (.P), or an underscore suffix (anatomy_NNN_3.csv,
// scenario_NNN_01_MENU_M.bin, snap_NNN_name_D.bin).
inline int CurrentNumber(const std::string& name) {
  enum class Tail { kNone, kPart, kSuffix };
  struct Shape { const char* prefix; const char* ext; Tail tail; };
  static const Shape kShapes[] = {
      {"wwe2k14_", ".log", Tail::kPart},     {"frames_", ".csv", Tail::kNone},
      {"mem_", ".csv", Tail::kNone},         {"flight_", ".txt", Tail::kNone},
      {"timeline_", ".csv", Tail::kNone},    {"anatomy_", ".csv", Tail::kSuffix},
      {"barrier_", ".csv", Tail::kNone},     {"perf_report_", ".txt", Tail::kNone},
      {"stacks_", ".txt", Tail::kNone},      {"events_", ".jsonl", Tail::kNone},
      {"scenario_", ".bin", Tail::kSuffix},  {"snap_", ".bin", Tail::kSuffix},
  };
  for (const Shape& s : kShapes) {
    const std::string prefix = s.prefix, ext = s.ext;
    if (name.rfind(prefix, 0) != 0 || name.size() <= prefix.size() + ext.size()) continue;
    if (name.substr(name.size() - ext.size()) != ext) continue;
    std::string mid = name.substr(prefix.size(), name.size() - prefix.size() - ext.size());
    if (s.tail == Tail::kPart) {  // NNN or NNN.P
      const size_t dot = mid.find('.');
      if (dot != std::string::npos) {
        if (!AllDigits(mid.substr(dot + 1))) continue;
        mid = mid.substr(0, dot);
      }
    } else if (s.tail == Tail::kSuffix) {  // NNN_<suffix>: letters, digits and underscores
      const size_t us = mid.find('_');
      if (us == std::string::npos || us + 1 >= mid.size()) continue;
      if (mid.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_", us + 1) !=
          std::string::npos)
        continue;
      mid = mid.substr(0, us);
    }
    if (AllDigits(mid) && mid.size() <= 6) return std::stoi(mid);
  }
  return -1;
}

// "frames_083.csv" -> "frames_083_prev.csv"; "wwe2k14_083.1.log" -> "wwe2k14_083.1_prev.log".
inline std::string PrevName(const std::string& base) {
  const size_t dot = base.rfind('.');
  return base.substr(0, dot) + "_prev" + base.substr(dot);
}

// Parses one file name. False when it is not a session file in any of the three shapes.
inline bool Parse(const std::string& name, SessionFile& f) {
  f.name = name;
  if (name.rfind("crash_", 0) == 0) {  // crash_NNN_<current name>, crash_NNNb_<...> when the number repeats
    const size_t us = name.find('_', 6);
    if (us == std::string::npos) return false;
    const std::string token = name.substr(6, us - 6);
    size_t digits = 0;
    while (digits < token.size() && token[digits] >= '0' && token[digits] <= '9') ++digits;
    if (digits == 0 || digits > 6) return false;
    for (size_t i = digits; i < token.size(); ++i)
      if (token[i] < 'a' || token[i] > 'z') return false;
    f.base = name.substr(us + 1);
    f.number = CurrentNumber(f.base);
    if (f.number < 0 || f.number != std::stoi(token.substr(0, digits))) return false;
    f.kind = Kind::kCrash;
    f.group = "crash_" + token;
    return true;
  }
  const int n = CurrentNumber(name);
  if (n >= 0) {
    f.base = name;
    f.number = n;
    f.kind = Kind::kCurrent;
    f.group = std::to_string(n);
    return true;
  }
  // A _prev name: strip the suffix and parse what is left.
  const size_t dot = name.rfind('.');
  if (dot != std::string::npos && dot >= 5 && name.substr(dot - 5, 5) == "_prev") {
    f.base = name.substr(0, dot - 5) + name.substr(dot);
    f.number = CurrentNumber(f.base);
    if (f.number < 0) return false;
    f.kind = Kind::kPrev;
    f.group = std::to_string(f.number) + "_prev";
    return true;
  }
  return false;
}

struct Group {
  Kind kind = Kind::kCurrent;
  int number = -1;
  std::vector<SessionFile> files;
  fs::file_time_type newest{};  // the newest file's time: the session's place in line
};

inline std::vector<Group> Scan(const fs::path& logs) {
  std::map<std::string, Group> by_group;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(logs, ec)) {
    if (!e.is_regular_file(ec)) continue;
    SessionFile f;
    if (!Parse(e.path().filename().string(), f)) continue;
    f.path = e.path();
    f.mtime = e.last_write_time(ec);
    f.size = e.file_size(ec);
    Group& g = by_group[f.group];
    g.kind = f.kind;
    g.number = f.number;
    if (g.files.empty() || f.mtime > g.newest) g.newest = f.mtime;
    g.files.push_back(std::move(f));
  }
  std::vector<Group> out;
  for (auto& [key, g] : by_group) out.push_back(std::move(g));
  // Newest session first. Time leads (the numbering restarts once rotation runs, so a repeated
  // number says nothing about order); the number breaks a tie inside one planted folder.
  std::sort(out.begin(), out.end(), [](const Group& a, const Group& b) {
    if (a.newest != b.newest) return a.newest > b.newest;
    return a.number > b.number;
  });
  return out;
}

inline std::vector<Group> OfKind(const std::vector<Group>& groups, Kind kind) {
  std::vector<Group> out;
  for (const Group& g : groups)
    if (g.kind == kind) out.push_back(g);
  return out;
}

inline void DeleteGroup(const Group& g, Result& r) {
  std::error_code ec;
  for (const SessionFile& f : g.files)
    if (fs::remove(f.path, ec)) ++r.files_deleted, r.bytes_freed += f.size;
  ++r.sessions_deleted;
}

// Renames every file of the group to its _prev name. The old _prev is deleted first by the caller,
// so a name in the way means something else owns it: that file is left alone rather than overwritten.
inline bool DemoteGroup(const fs::path& logs, const Group& g) {
  bool ok = true;
  std::error_code ec;
  for (const SessionFile& f : g.files) {
    const fs::path dst = logs / PrevName(f.base);
    if (fs::exists(dst, ec)) { ok = false; continue; }
    fs::rename(f.path, dst, ec);
    if (ec) ok = false;
  }
  return ok;
}

// Renames every file of the group to crash_NNN_<name>. The number repeats once rotation runs, so a
// taken token grows a letter (crash_083b_...) until the whole group fits under it.
inline bool CrashGroup(const fs::path& logs, const Group& g, const std::vector<Group>& taken) {
  char num[16];
  std::snprintf(num, sizeof num, "%03d", g.number);
  for (std::string suffix; suffix.size() <= 2;) {
    const std::string token = std::string(num) + suffix;
    bool free_token = true;
    for (const Group& t : taken)
      if (t.kind == Kind::kCrash && !t.files.empty() && t.files[0].group == "crash_" + token) free_token = false;
    if (free_token) {
      bool ok = true;
      std::error_code ec;
      for (const SessionFile& f : g.files) {
        const fs::path dst = logs / ("crash_" + token + "_" + f.base);
        if (fs::exists(dst, ec)) { ok = false; continue; }
        fs::rename(f.path, dst, ec);
        if (ec) ok = false;
      }
      return ok;
    }
    // "" -> "b" -> "c" ... (the first crash of a number carries no letter)
    if (suffix.empty()) suffix = "b";
    else if (suffix.back() < 'z') ++suffix.back();
    else suffix += 'b';
  }
  return false;
}

// The crash cap: the newest kCrashSessionsKept stay, the rest go. `groups` is newest first.
inline void CapCrash(const std::vector<Group>& groups, Result& r) {
  const std::vector<Group> crash = OfKind(groups, Kind::kCrash);
  for (size_t i = kCrashSessionsKept; i < crash.size(); ++i) DeleteGroup(crash[i], r);
}

}  // namespace detail

// The launcher-start fold: a folder from before rotation (or a backlog from any cause) becomes the
// fixed shape without losing the last two sessions. The newest session stays current - the ladder,
// the share zip and the diagnostic resume have just read it under that name - the second steps down
// to _prev when no _prev exists yet, everything older is deleted, and the crash cap applies.
inline Result PruneBacklog(const fs::path& logs) {
  Result r;
  std::error_code ec;
  if (!fs::is_directory(logs, ec)) return r;
  const std::vector<detail::Group> groups = detail::Scan(logs);
  const std::vector<detail::Group> current = detail::OfKind(groups, detail::Kind::kCurrent);
  const std::vector<detail::Group> prev = detail::OfKind(groups, detail::Kind::kPrev);
  for (size_t i = 1; i < prev.size(); ++i) detail::DeleteGroup(prev[i], r);  // one _prev, the newest
  for (size_t i = 1; i < current.size(); ++i) {
    if (i == 1 && prev.empty() && detail::DemoteGroup(logs, current[i])) ++r.demoted;
    else detail::DeleteGroup(current[i], r);
  }
  detail::CapCrash(groups, r);
  return r;
}

// The new-session rotation, in Play() before the game starts. The current session steps down to
// _prev (clean or unknown ending; the old _prev is deleted), aside to crash_* (abnormal ending; the
// old _prev stays, or the second-newest session becomes it when there is none), or is deleted (not a
// player session). Any backlog behind it goes, and the crash cap applies.
inline Result RotateForNewSession(const fs::path& logs, End end) {
  Result r;
  std::error_code ec;
  if (!fs::is_directory(logs, ec)) return r;
  const std::vector<detail::Group> groups = detail::Scan(logs);
  const std::vector<detail::Group> current = detail::OfKind(groups, detail::Kind::kCurrent);
  const std::vector<detail::Group> prev = detail::OfKind(groups, detail::Kind::kPrev);
  if (current.empty()) {  // nothing ran yet (or a share after rotation): only the caps apply
    for (size_t i = 1; i < prev.size(); ++i) detail::DeleteGroup(prev[i], r);
    detail::CapCrash(groups, r);
    return r;
  }
  const bool demote = end == End::kClean || end == End::kUnknown;
  if (demote) {
    for (const detail::Group& g : prev) detail::DeleteGroup(g, r);  // the old _prev makes room
    if (detail::DemoteGroup(logs, current[0])) ++r.demoted;
    for (size_t i = 1; i < current.size(); ++i) detail::DeleteGroup(current[i], r);
  } else {
    if (end == End::kAbnormal && detail::CrashGroup(logs, current[0], groups)) ++r.crash_kept;
    else if (end == End::kAbnormal) detail::DeleteGroup(current[0], r);  // could not set it aside: never block PLAY
    else detail::DeleteGroup(current[0], r);                              // not a player session
    for (size_t i = 1; i < prev.size(); ++i) detail::DeleteGroup(prev[i], r);
    for (size_t i = 1; i < current.size(); ++i) {
      // No _prev yet and a clean session behind the crash: it becomes _prev, the rest go.
      if (i == 1 && prev.empty() && detail::DemoteGroup(logs, current[i])) ++r.demoted;
      else detail::DeleteGroup(current[i], r);
    }
  }
  // The cap counts the session just set aside too, so rescan rather than trust the old list.
  detail::CapCrash(detail::Scan(logs), r);
  return r;
}

// The _prev and crash files the report zip carries, beside the current session: per session the log,
// its oldest rotated part (the run's start, as with the current session), the frame and memory
// tables and the flight dump. Newest session first.
inline std::vector<fs::path> PrevAndCrashFiles(const fs::path& logs) {
  std::vector<fs::path> out;
  std::error_code ec;
  if (!fs::is_directory(logs, ec)) return out;
  for (const detail::Group& g : detail::Scan(logs)) {
    if (g.kind == detail::Kind::kCurrent) continue;
    const detail::SessionFile *log = nullptr, *oldest_part = nullptr;
    long most = -1;
    for (const detail::SessionFile& f : g.files) {
      if (f.base.rfind("wwe2k14_", 0) != 0) continue;
      const std::string stem = f.base.substr(0, f.base.size() - 4);
      const size_t dot = stem.find('.', 8);
      if (dot == std::string::npos) log = &f;
      else if (const long part = std::stol(stem.substr(dot + 1)); part > most) most = part, oldest_part = &f;
    }
    if (log) out.push_back(log->path);
    if (oldest_part) out.push_back(oldest_part->path);
    for (const char* want : {"frames_", "mem_", "flight_"})
      for (const detail::SessionFile& f : g.files)
        if (f.base.rfind(want, 0) == 0) out.push_back(f.path);
  }
  return out;
}

}  // namespace mlauncher::log_rotation
