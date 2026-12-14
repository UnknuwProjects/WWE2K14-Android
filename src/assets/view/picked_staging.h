#pragma once
// S170 (folder audit): pruning for the Superstar Importer's picked-file staging,
// <files>/importer/picked/<pick>/ (mods_android.cpp PickFiles kinds 1 and 2).
//
// A picked copy is staging, not storage: once a source is copied into the pack
// (<mods>/superstars/sources) the importer clears the whole picked folder (ui_importer.cpp
// CleanPicked), and an uploaded picture lives in the draft's pixels after that. What is left
// behind is therefore only ever abandoned staging - a cancelled pick, a refused file, an
// importer closed mid-edit, a crash - and it used to accumulate one folder per pick forever.
//
// The rule: staging from an earlier run is deleted when the viewer starts, before any pick of
// this run exists, so nothing in use can be touched; a pick that ends with no file (cancelled
// or refused) removes its own staging folder at once. A pick still being edited in this run is
// never pruned - it is cleared by CleanPicked when its source lands in the pack, as before.
#include <filesystem>

namespace view::picked_staging {

namespace fs = std::filesystem;

// Deletes every staging folder an earlier run left under <files>/importer/picked. Called once
// at viewer start (RegisterModsPlatform), when this process holds no pick yet.
inline void PruneLeftovers(const fs::path& files_dir) {
  if (files_dir.empty()) return;
  std::error_code ec;
  fs::remove_all(files_dir / "importer" / "picked", ec);
}

// Removes one pick's staging folder after the picker answered with no file for it.
inline void RemovePick(const fs::path& dest) {
  if (dest.empty()) return;
  std::error_code ec;
  fs::remove_all(dest, ec);
}

}  // namespace view::picked_staging
