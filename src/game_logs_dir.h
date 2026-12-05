// The logs folder: every log the game writes goes here, in logs/ under the
// data root (the game folder on the phone). The activity names it in
// WWE2K14_LOGS_DIR before the game starts (GameActivity, ViewerActivity);
// without it (the PC, or an older build) it is logs/ under the working
// folder, exactly as before — which is the same place, since the working
// folder is the data root. The SDK's own wwe2k14_NNN.log lands there
// directly: the SDK creates it beside the working folder. The launcher only
// sweeps up game logs left behind in the old logs home, 0/WWE2K14/logs
// (src\launcher_mobile\logs_sweep.h).
#pragma once

#include <cstdlib>
#include <filesystem>

#include "platform/compat.h"  // AppFolder: WWE2K14_FILES_DIR, else the working folder

namespace wwe2k14 {

inline std::filesystem::path GameLogsDir() {
  if (const char* d = std::getenv("WWE2K14_LOGS_DIR"); d && *d) return std::filesystem::u8path(d);
  return compat::AppFolder() / "logs";
}

}  // namespace wwe2k14
