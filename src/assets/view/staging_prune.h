#pragma once
// S171 (folder audit, beta.2 reconciliation): bounds for two viewer/importer staging folders that
// otherwise only ever grow. Both hold copies whose source stays elsewhere, so pruning them can
// never lose the player's own files; the player's way back from a REMOVE (viewer/removed/) is
// data, not staging, and nothing here touches it.
//
// - viewer/mod_frames: decoded tron/banner frames (.rgba, mods_lookup.h LoadScaled: one per tron
//   file version, older versions of the same file dropped when a new one is written). The source
//   videos stay in the mods folder; what grows without a bound is frames of files that moved or
//   went away (a new path is a new cache name). On the phone frames are only read (no decoder
//   there), so dropping the oldest only loses a preview whose video is still in mods.
// - importer/preview/characters: the one pac copy the importer preview shows (DoImporterPreview
//   clears characters/ the same way before each new preview, and the source stays in
//   mods/superstars/sources). Left behind after the importer closes it is pure scratch. Only
//   characters/ is cleared: anything else under preview/ is not this scratch copy and stays.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <system_error>
#include <vector>

namespace view::staging_prune {

namespace fs = std::filesystem;

// Keeps the newest decoded frames only: at most 64 files and 32 MiB in total, checked once at
// viewer start, before anything decodes. Only .rgba files count or go: anything else in the
// folder (and any subfolder) is left alone. Idempotent: a second run finds nothing to drop.
inline void PruneFrameCache(const fs::path& dir) {
  if (dir.empty()) return;
  struct Frame {
    fs::path file;
    fs::file_time_type when;
    std::uintmax_t bytes = 0;
  };
  std::vector<Frame> frames;
  std::error_code ec;
  for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code e2;
    if (!it->is_regular_file(e2) || e2 || it->path().extension() != ".rgba") continue;
    const fs::file_time_type when = it->last_write_time(e2);
    if (e2) continue;
    const std::uintmax_t bytes = it->file_size(e2);
    if (e2) continue;
    frames.push_back({it->path(), when, bytes});
  }
  std::sort(frames.begin(), frames.end(), [](const Frame& a, const Frame& b) { return a.when > b.when; });
  std::size_t kept = 0;
  std::uintmax_t kept_bytes = 0;
  for (const Frame& f : frames) {
    if (kept < 64 && kept_bytes + f.bytes <= (32ull << 20)) {
      ++kept, kept_bytes += f.bytes;
      continue;
    }
    fs::remove(f.file, ec);
    ec.clear();
  }
}

// Drops the preview pac copy an earlier importer session left under <preview>/characters. Called
// once at importer start, before this session shows any preview, so nothing in use is touched.
inline void PrunePreviewCharacters(const fs::path& preview_dir) {
  if (preview_dir.empty()) return;
  std::error_code ec;
  fs::remove_all(preview_dir / "characters", ec);
}

}  // namespace view::staging_prune
