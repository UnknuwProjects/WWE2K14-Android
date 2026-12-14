#pragma once
// The SDK's own game log (logs/wwe2k14_NNN.log) is created beside the working folder, which is the data
// root, so it lands in the root's logs/ directly. What the launcher still sweeps, at every start (App::Start,
// before the ladder reads the logs) and when the game is not running, is the game logs left behind in the old
// logs home, 0/WWE2K14/logs (no space, legacy), from before the storage revert. Pure C++ (no SDL, no ImGui) so the PC test
// (tools\tests\logs_sweep_test.cpp) runs it on planted folders.
//
// The newest run's log is the numbering anchor: the SDK numbers its next log from the newest one still
// beside the working folder it runs in, which is the canonical root, so the anchor's verified copy in the
// root's logs/ is the anchor now and the legacy copy goes once that copy is verified. Nothing runs with
// the legacy folder as its working folder any more (the native fallback names the spaced canonical
// folder), so leaving the anchor behind would only keep the legacy folder alive forever. Everything older
// moves (newer wins per file, never deleted before its destination copy is verified); a destination that
// already holds a newer, different log keeps both copies where they are for UserFolder.java's fold, which
// keeps the older beside the newer with a .1 suffix.
#include <chrono>
#include <filesystem>
#include <string>

namespace mlauncher::logs_sweep {

namespace fs = std::filesystem;

// This run's number from a game-log name (wwe2k14_039.log, or a rotated part wwe2k14_039.1.log), or -1 when
// the name is not a game log at all. The names are zero-padded to three digits.
inline int GameLogNumber(const std::string& name) {
  if (name.rfind("wwe2k14_", 0) != 0 || name.size() < 12 || name.substr(name.size() - 4) != ".log") return -1;
  const std::string stem = name.substr(0, name.size() - 4);
  const size_t dot = stem.find('.', 8);
  const std::string digits = dot == std::string::npos ? stem.substr(8) : stem.substr(8, dot - 8);
  if (digits.empty() || digits.find_first_not_of("0123456789") != std::string::npos) return -1;
  if (dot != std::string::npos) {  // a rotated part: the rest is its part number, digits only
    const std::string part = stem.substr(dot + 1);
    if (part.empty() || part.find_first_not_of("0123456789") != std::string::npos) return -1;
  }
  return std::stoi(digits);
}

// True when the file is the newest run's game log, or one of its rotated parts: the numbering anchor.
inline bool IsAnchor(const std::string& name, int newest) {
  return newest >= 0 && GameLogNumber(name) == newest;
}

struct SweepResult {
  int moved = 0;    // older game logs moved over (their source deleted after the copy verified)
  int copied = 0;   // the newest run's log and parts, copied verified and their legacy copies removed
  int kept = 0;     // already over there (the destination holds this file, or a newer one)
};

// Newer wins per file: the destination already holds this file (or a newer one) when it exists and is at least
// as new by time, or as new by time and at least as big.
inline bool DestinationHolds(const fs::path& src, const fs::path& dst) {
  std::error_code ec1, ec2, ec3;
  if (!fs::is_regular_file(dst, ec1)) return false;
  const auto st = fs::last_write_time(src, ec2), dt = fs::last_write_time(dst, ec3);
  if (ec2 || ec3) return false;
  if (dt > st) return true;
  if (dt < st) return false;
  return fs::file_size(dst, ec1) >= fs::file_size(src, ec2);
}

// Copies a file and checks the copy holds what the source holds (size); false when it could not be made.
inline bool CopyVerified(const fs::path& src, const fs::path& dst) {
  std::error_code ec;
  fs::create_directories(dst.parent_path(), ec);
  if (!fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec) || ec) return false;
  std::error_code ec1, ec2;
  return fs::file_size(src, ec1) == fs::file_size(dst, ec2) && !ec1 && !ec2;
}

// Moves the SDK's game logs from the old logs folder (the old logs home, 0/WWE2K14/logs, no space) into
// the root's logs/ folder. The newest run's log and its rotated parts are copied, verified, and their
// legacy copies then removed (the verified copy is the numbering anchor now); everything older moves, and
// a source file is deleted only once its destination copy is verified. The legacy logs folder, and its
// parent, go when they are empty afterwards.
// Other files are untouched: the rest is written straight to the new folder, or moved once by the migration.
// Nothing happens when the two folders are the same, or the old one is not there.
inline SweepResult SweepGameLogs(const fs::path& old_logs, const fs::path& new_logs) {
  SweepResult r;
  std::error_code ec;
  if (!fs::is_directory(old_logs, ec)) return r;
  const fs::path old_c = fs::weakly_canonical(old_logs, ec), new_c = fs::weakly_canonical(new_logs, ec);
  if (!ec && old_c == new_c) return r;
  int newest = -1;
  for (const auto& e : fs::directory_iterator(old_logs, ec)) {
    const int n = GameLogNumber(e.path().filename().string());
    if (n > newest) newest = n;
  }
  fs::create_directories(new_logs, ec);
  for (const auto& e : fs::directory_iterator(old_logs, ec)) {
    const std::string name = e.path().filename().string();
    if (GameLogNumber(name) < 0) continue;  // not a game log: not this sweep's work
    const fs::path dst = new_logs / name;
    if (DestinationHolds(e.path(), dst)) {
      ++r.kept;
      continue;
    }
    // Session 168 (log rotation): a session the rotation already stepped down to _prev, or set aside
    // as crash_*, in the new folder must not be swept back in under its old name - the anchor copy
    // left in the old folder would resurrect a deleted session at every launcher start.
    {
      const std::string stem = name.substr(0, name.size() - 4);
      std::error_code xec;
      bool rotated = fs::is_regular_file(new_logs / (stem + "_prev.log"), xec);
      if (!rotated)  // crash_NNN_<name> or crash_NNNb_<name>: any crash file ending in this name
        for (const auto& d : fs::directory_iterator(new_logs, xec)) {
          const std::string dn = d.path().filename().string();
          if (dn.rfind("crash_", 0) == 0 && dn.size() > name.size() + 1 &&
              dn.substr(dn.size() - name.size() - 1) == "_" + name) {
            rotated = true;
            break;
          }
        }
      if (rotated) {
        ++r.kept;
        continue;
      }
    }
    if (IsAnchor(name, newest)) {  // the anchor: copied verified, then the legacy copy goes
      if (CopyVerified(e.path(), dst)) {
        std::error_code rec;
        fs::remove(e.path(), rec);
        ++r.copied;
      }
      continue;
    }
    std::error_code rec;
    fs::rename(e.path(), dst, rec);  // the same storage: instant
    if (!rec) {
      ++r.moved;
      continue;
    }
    if (CopyVerified(e.path(), dst)) {  // a rename that could not be made: copy, then delete the verified source
      fs::remove(e.path(), rec);
      ++r.moved;
    }
  }
  // The legacy folder goes when the sweep emptied it (remove only succeeds on an empty folder).
  std::error_code rec;
  if (fs::remove(old_logs, rec)) fs::remove(old_logs.parent_path(), rec);
  return r;
}

}  // namespace mlauncher::logs_sweep
