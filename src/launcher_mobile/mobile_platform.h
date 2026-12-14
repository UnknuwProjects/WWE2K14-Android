// wwe2k14 phone launcher - what the phone does for it (Session 71). One header, two implementations:
// platform_android.cpp (calls into LauncherActivity.java over JNI) and platform_desktop.cpp (the PC test build: the
// same launcher in a phone-shaped window, so it can be checked without a phone).
//
// Everything slow or owned by the system (file pickers, copying DLC, the share sheet, GitHub) answers later with an
// Event; the UI thread collects them with PollEvent once per frame.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "../launcher/update_check.h"
#include "driver_feed.h"  // v0.6.0 (driver packs): Event::offers

namespace mlauncher {
// A path as UTF-8 in a std::string (C++20's u8string() is a std::u8string).
inline std::string U8(const std::filesystem::path& p) {
  const std::u8string s = p.u8string();
  return std::string(s.begin(), s.end());
}
}  // namespace mlauncher

namespace mlauncher::platform {

namespace fs = std::filesystem;
namespace driver_feed = wwe2k14::driver_feed;  // v0.6.0 (driver packs): Event::offers

struct Event {
  enum Kind {
    kGamePicked,     // a = the address (content:// or a path), b = the name; ok = false: cancelled
    kDlcAdded,       // a = what happened (shown)
    kSavesExported,  // a = what happened
    kSavesImported,  // a = what happened
    kUpdate,         // update = GitHub's answer
    kBack,           // Android's Back gesture
    kMessage,        // a = text to show
    kDriverImported, // a = what happened (shown), b = the new driver's folder; ok = false: not imported
    kUpdateProgress, // Session 81: a = "done total" bytes of the update's download
    kUpdateDownloaded, // Session 81: ok = downloaded and checked; else a = why not
    kTronZipPicked,    // Session 98 (IMPORT TRON PREVIEWS): a = the picked zip's address (content:// or a path), b = its name
    kSongsAdded,       // Lane 286 (MUSIC): a = what happened (shown), b = the theme stem ("" = new songs); ok = false: nothing / not all added
    kTextEntered,      // Lane 286: a = the text typed in PromptText, b = its tag; ok = false: cancelled
    kUserFolder,       // S113 ANDSTORE: a change of the player's files folder ended: ok = it changed; a = what happened ("" = cancelled)
    kLogosPicked,      // S113 ANDLOGO: pictures copied by PickLogos (ok = at least one); a = what happened (shown). = LauncherActivity.EV_LOGOS_PICKED
    kVideoPicked,      // S114 TRONSPHONE: PickVideo's copy (ok = copied); a = its file name in PickVideo's folder, or why not; b = the purpose. = EV_VIDEO_PICKED
    kDriverFeed,       // v0.6.0 (driver packs): a = a driver feed's GitHub answer (releases list), b = its address; ok = false: not fetched. = EV_DRIVER_FEED
  } kind = kMessage;
  bool ok = true;
  std::string a, b;
  launcher::UpdateInfo update;
  std::vector<driver_feed::Offer> offers;  // v0.6.0: kDriverFeed, the packs the answer offers
};

// What the game's activity needs besides the command line (ANDROID_PLAN F1: the touch controls).
struct TouchChoice {
  int mode = 0, size = 100, opacity = 70;
  bool vibrate = false;
  int button_style = 0;  // S141: 0 Xbox letters, 1 PlayStation shapes (the look only)
};

void Init(int argc, char** argv);
// The one canonical root (the game folder, a folder the player picked, or 0/WWE 2K14 with a space while no
// game folder is known): the working folder and the player-data folder, one path. Asked fresh on the phone,
// so a folder change is followed in the same session (ReloadUserFolder).
fs::path FilesDir();
// The logs folder: logs/ under the data root, wherever the root is (the phone: from Java, jLogsDir;
// the PC: logs/ under the files folder, as before).
fs::path LogsDir();
// The old logs home, 0/WWE2K14/logs (no space, legacy), from before the storage revert: the sweep's source
// only, never written to, so game logs left
// there still find their way into LogsDir(). On the PC it is the same folder as LogsDir(), so the sweep is
// a no-op there.
fs::path LegacyLogsDir();
// S113 ANDSTORE (Jarrod 2026-12-02): where the player's own files are. UserFolder.java decides it (the one place); the game gets the same
// folders from GameActivity. state: "unasked" (never chosen yet), "default" (the game folder, or the WWE 2K14 folder on the phone's storage
// while no game folder is known yet), "shared" (a folder the player picked), "moving" (a move has not finished), "lost" (the shared folder,
// the game folder, or All files access is gone).
// root holds mods/, dlc/ and game/; saves is the game's save folder (its --user_data_root); offered = the default folder offered first.
struct UserFolder {
  std::string state = "default";
  fs::path root, saves;
  std::string offered;
};
UserFolder GetUserFolder();
// how: "default" (the offered folder), "pick" (the system's folder picker). Asks for All files
// access when a shared folder needs it, moves the files, answers kUserFolder.
void ChangeUserFolder(const std::string& how);
// A name for the platform's log lines ("android" / "desktop").
const char* Name();
// Session 72 (Android drivers): the app's native library folder, where the bundled custom Vulkan drivers are
// (empty on the PC test build: no drivers to offer).
fs::path NativeLibDir();
// Session 72 part 8 (a player: "upload their own drivers from their storage"): where the player's own drivers are, one
// folder each with wwe2k14_driver.json (the phone: internal storage, getFilesDir()/drivers; the external files folder
// cannot hold loadable code). ImportDriver lets the player pick a driver .zip or .so and copies it there
// (DriverImport.java), answering with kDriverImported; the PC test build has no import (make the folders by hand).
fs::path DriversDir();
void ImportDriver(const fs::path& drivers_dir);

void PickGameFile();
// A path the launcher can read the picked game file through (the phone: /proc/self/fd/N of a file it opened from the
// address), or empty when it cannot be opened (moved, deleted, access lost).
std::string OpenGameFile(const std::string& address);
// Copies the files the player picks into `dlc_dir` (packs as they sit on the console's drive).
void AddDlc(const fs::path& dlc_dir);
// The system's share sheet with these files (logs).
void Share(const std::vector<fs::path>& files);
// A .zip of the save folder to a place the player picks / the save folder replaced from one (the old one kept as
// <save>.before_import).
void ExportSaves(const fs::path& save_dir);
void ImportSaves(const fs::path& save_dir);
// Session 98 (IMPORT TRON PREVIEWS): the system's file picker for the PC launcher's EXPORT FOR PHONE zip (answers kTronZipPicked).
// OpenPickedZip gives a path the launcher reads it through in place (the phone: /proc/self/fd/N; empty = it cannot be read in place,
// e.g. a cloud folder that streams), ClosePickedZip lets it go after the import.
void PickTronZip();
std::string OpenPickedZip(const std::string& address);
void ClosePickedZip();
// Lane 286 (custom music on the phone, MODS > MUSIC): the system file picker for songs (answers kSongsAdded). stem "" = several files
// moved into `dir` under their own names (NEW SONGS); a stem such as "343" = one file moved as 343.<its extension> (a wrestler's
// theme). PromptText: a one-line text box (renaming a song), answers kTextEntered with the same tag.
// The move: a picked file is staged in `dir` first and its original is removed only when the native side has installed it in its
// final place (SourceInstalled, below); a refused or cancelled install leaves the original alone.
void PickAudio(const fs::path& dir, const std::string& stem);
void PromptText(const std::string& title, const std::string& initial, const std::string& tag);
// The staged file at `staged_path` is installed in its final place: the platform may remove the picked original now (the phone:
// LauncherActivity.jModSourceInstalled; the PC test build: nothing - it must never delete the user's files). Called only on a
// verified install (the file is whole where the game reads it); never on a refusal, a cancel, or a failed copy.
void SourceInstalled(const std::string& staged_path);
// S113 ANDLOGO (MODS > LOGOS): the system picker for pictures (several). Each is moved into `dir` as pick<ms>_<kk>.orig.<ext> (its own bytes)
// and pick<ms>_<kk>.png (the picture the game reads; the phone decodes it with Android's BitmapFactory); answers kLogosPicked. The picked
// original is removed once the logo is written into the save (SourceInstalled, above).
void PickLogos(const fs::path& dir);
// S114 TRONSPHONE (MODS > TRONS): the system picker for one video (MP4 / MOV / MKV / BIK2), moved into `dir` under its own name; answers
// kVideoPicked with `purpose` carried back unchanged (the TRONS page's tag, src\launcher\trons_page_core.h Purpose). The picked original
// is removed once the installed copy is verified whole.
void PickVideo(const fs::path& dir, const std::string& purpose);
void CheckForUpdate(const std::string& version);
// Session 81: the launcher installs its own updates. DownloadUpdate fetches the release's APK (GitHub release downloads only)
// and checks its SHA-256 (kUpdateProgress ..., then kUpdateDownloaded); InstallUpdate hands the file to Android's installer
// (the player taps Install); ClearUpdate deletes the downloaded file (the app is up to date).
void DownloadUpdate(const std::string& url, const std::string& sha256);
void InstallUpdate();
void ClearUpdate();
// v0.6.0 (driver packs): fetch a driver feed (one driver repo's GitHub releases; answers kDriverFeed) and download
// one offered pack (GitHub release downloads of the driver repos only; the pack is imported through DriverImport and
// answers kDriverImported, like a picked file). The phone's own driver stays the default: a pack is opt-in.
void FetchDriverFeed(const std::string& url);
void DownloadDriver(const std::string& url, const std::string& sha256);
void OpenUrl(const std::string& url);
// Starts the game with these arguments (game_address: the picked file, opened by the game's own process) and closes
// the launcher.
void StartGame(const std::vector<std::string>& args, const std::string& game_address, const TouchChoice& touch);
// Session 98 (Arena Viewer phone port, stage C): ARENA VIEWER - ViewerActivity (libviewer.so, its own process) over the launcher with
// the viewer's arguments (game_address as for StartGame: a "@GAME_FD@" argument becomes the file the viewer's process opens).
void StartViewer(const std::vector<std::string>& args, const std::string& game_address);
// Session 74: the touch controls' edit screen (TouchEditActivity) at this Size / Opacity / button style; it saves
// FilesDir()/touch_layout.txt (no file = the default places).
void EditTouchLayout(int size, int opacity, int button_style);
// Session 93 (M6 step 2): what identifies this phone's GPU stack for the shader precompile's stamp - the build fingerprint
// (a system update can change the Vulkan driver, and with it the translator's device limits). "desktop" on the PC test build.
std::string DeviceKey();
// Session 98: whether the game's process (":game") is alive - the launcher's view of a running tron export (BUILD TRON PREVIEWS
// can run behind the launcher). Always false on the PC test build.
bool GameAlive();
// Session 98 (review): ends the game's process (STOP on a stuck tron export). Nothing on the PC test build.
void KillGame();
// Leaves the app (Back on the main page).
void Quit();
// The screen's size in pixels, landscape (width >= height).
void ScreenSize(int& w, int& h);

bool PollEvent(Event& e);
void Post(Event e);  // any thread

}  // namespace mlauncher::platform
