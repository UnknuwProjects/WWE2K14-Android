#pragma once
// S170 (folder audit): the one rule for every save backup the launcher makes.
//
//   - A backup is a set-aside copy of the save, never an edit of the save itself. The kinds are
//     the snapshots before PLAY (save_snapshots/snap0 and snap1, alternating), the save set aside
//     by a snapshot restore (<save>.before_restore) and the save set aside by a .zip import
//     (<save>.before_import, SaveZip.java, which mirrors this rule).
//   - Each kind keeps the newest two. When a third needs the name, the older set-aside copy moves
//     to <name>_old and the previous _old is deleted: that deletion, of the oldest copy of the
//     same kind only, is the one place a backup is ever removed, and it happens only while a new
//     backup of that kind is being made. Nothing is pruned at start-up, so a backup left by an
//     older version stays exactly where it is until its own kind rotates.
//   - Every step is written to save_backups.txt beside the save folder (one line per step:
//     time, action, folder name), so a removal is never silent: the journal says what went, when,
//     and what replaced it. The journal is append-only and small; it is not itself rotated.
//   - The game's caches (cache/ and cache_partition/ inside the save) are not part of a backup:
//     snapshots leave them out, and a restore or an import carries the current ones over. A .zip
//     export keeps cache_partition/ (match replays the player may want) and leaves cache/ out.
//
// Pure C++ (no SDL, no ImGui) so the host fixture runs it on planted folders.
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>

namespace mlauncher::save_backups {

namespace fs = std::filesystem;

// One journal line: "2026-12-14 23:40 kept saves.before_restore". Best effort: a journal that
// cannot be written never blocks the backup it describes.
inline void Journal(const fs::path& beside_save, const char* action, const std::string& name) {
  std::error_code ec;
  fs::create_directories(beside_save, ec);
  char stamp[32] = "";
  const std::time_t now = std::time(nullptr);
  std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M", std::localtime(&now));
  std::ofstream out(beside_save / "save_backups.txt", std::ios::app);
  if (out) out << stamp << ' ' << action << ' ' << name << '\n';
}

// Sets the save folder aside under <save name><suffix> (".before_restore" here, ".before_import"
// in SaveZip.java), keeping the newest two of that kind: an existing set-aside copy moves to
// <name>_old first, and the _old it replaces is deleted. Both steps are journaled. Returns the
// set-aside path, or an empty path when there was no save to set aside or the move failed (the
// save is then still where it was, except that the older copies may already have rotated).
inline fs::path SetAside(const fs::path& save_dir, const std::string& suffix) {
  std::error_code ec;
  if (!fs::is_directory(save_dir, ec)) return {};
  const fs::path parent = save_dir.parent_path();
  const std::string base = save_dir.filename().string() + suffix;
  const fs::path aside = parent / base;
  const fs::path older = parent / (base + "_old");
  if (fs::exists(aside, ec)) {
    if (fs::exists(older, ec)) {
      fs::remove_all(older, ec);
      if (!ec) Journal(parent, "removed oldest", base + "_old");
      ec.clear();
    }
    fs::rename(aside, older, ec);
    if (ec) return {};
    Journal(parent, "kept as older", base + "_old");
  }
  fs::rename(save_dir, aside, ec);
  if (ec) return {};
  Journal(parent, "kept", base);
  return aside;
}

}  // namespace mlauncher::save_backups
