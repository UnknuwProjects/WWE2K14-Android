// wwe2k14 phone launcher (Session 71, ANDROID_PLAN F4; Jarrod 2026-10-28: "Port the PC launcher", both
// orientations as "enterable menus with a top left hamburger menu to get back").
//
// Dear ImGui on SDL3's renderer, in its own Android process (LauncherActivity); PLAY hands the game its command line
// and closes the launcher (the game runs in a fresh process, GameActivity). The look is the game's own menu chrome
// (work/ui-design-language.md, from the decoded menu art): near-black plates with red rules, white all-caps text in
// the game's menu font read from the player's own files (game_font.h), the red parallelogram for a selection, the
// gold fill on sliders, and the logo traced by Jarrod. The same file builds as a Windows test program
// (platform_desktop.cpp) so the pages can be checked in a phone-shaped window without a phone:
//   wwe2k14_launcher_mobile.exe [--window WxH] [--scale S] [--files DIR] [--screen WxH]
//                               [--page N] [--shot FILE.png] [--frames N] [--scroll PX] [--select N]
//                               [--tap X,Y] [--quit-ms N] [--check] [--share-test] [--import-trons ZIP]
// --shot draws --frames frames (default 4) of page N, saves the window as a PNG and quits (tools\android\
// launcher_shots.ps1 uses it). --tap sends a touch tap at the 3rd frame, --quit-ms quits after N ms (Session 72: the
// frame pacing check; launcher.log shows when the page came and how many frames were drawn). --share-test makes
// SHARE's zip (<files>/logs/share/wwe2k14_report_NNN.zip, its path in launcher.log) without a share sheet and quits.
#include "../thread_cpu.h"   // S105 A10: the threads: line
#include "../thread_name.h"  // S102 H1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <atomic>  // S105 A10
#include <condition_variable>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>  // Session 101: the superstars build before PLAY
#include <string>
#include <thread>  // S105 A10
#include <vector>

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include "imgui_internal.h"  // ClearActiveID (a touch drag that scrolls must not press the button it started on)
#include "../kinetic_scroll_imgui.h"  // S112 SCROLLFEEL: the finger scroll and its fling (TouchScroll)

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG  // S112 MODSHOME: the MODS tiles' picture (mods_tile_bg.jpg)
#include "stb_image.h"
#include "../launcher/logo_write.h"  // S113 LOGOWRITE: the logo import both launchers share (save reader, backups, writer; needs stb_image above)
#include "logo_originals.h"              // S113 ANDLOGO: 2K14_LOGO<N>.<ext>, the picked files kept in the player's folder

#include "../dlc_catalog.h"
#include "../launcher/disc_image.h"
#include "../launcher/dlc_names.h"
#include "../launcher/game_font.h"
#include "../launcher/launcher_theme.h"
#include "../launcher/mods_home.h"  // S112 MODSHOME: the MODS home's tiles (shared with the PC launcher; needs stb_image above)
#include "../launcher/markdown_imgui.h"
#include "../launcher/update_check.h"
#include "../launcher/indonesian_install.h"  // the Indonesian pack's install (Phase 2, distribution)
#include "../launcher/wm30_list.h"
#include "mobile_platform.h"
#include "mobile_settings.h"
#include "diag_system.h"  // Session 95: system.txt of the diagnostic run
#include "../diag_plan.h"   // Session 95: the diagnostic run (shared with the PC launcher)
#include "../diag_logcut.h"  // Session 95 (diag4): the game log cut for the zip (shared)
#include "phone_check.h"  // Session 73: CHECK THIS PHONE and how the last game run ended
#include "ladder.h"  // Session 95 (LADDER): run history, SAFE MODE steps, the cards
#include "logs_sweep.h"  // game logs left in the old logs home, swept into logs/ at start
#include "log_rotation.h"  // Session 168: the logs folder keeps current + _prev + crash_* sessions only
#include "save_backups.h"  // S170: the one save-backup rule (two of each kind, journaled)
#include "share_report.h"  // Session 73: report.txt in the shared zip
#include "../launcher/report_findings.h"  // S105 C0b: findings.txt in the shared zip (the C++ port of tools\report\triage.py, shared with the PC launcher)
#include "../renderer/present_probe.h"  // S114 MALIDIAG: kFlagFile (the game's present band-aid; std only)
#include "zip_writer.h"
#include "../launcher/report_redact.h"  // S108 MOB: every text the phone zips goes through the same redaction as the PC's (PhoneRules)
#include "cpu_block.h"                  // S108 MOB: the CPU block of report.txt
#include "../tron_zip.h"  // Session 98: IMPORT TRON PREVIEWS (ZIP), the PC launcher's EXPORT FOR PHONE
#include "../tron_files_core.h"           // S114 TRONSPHONE: a superstar's tron video (the PC launcher's AssignTron / RevertTron rule)
#include "../tron_auto_on_core.h"         // S112 TRONAUTOON: an assigned tron turns USE MY VIDEOS on (App::TronVideosOn)
#include "../tron_slots_ui_core.h"        // S114 TRONSPHONE: the custom tron slots (the PC launcher's CUSTOM TRONS rule)
#include "../tron_sheet_core.h"           // S114 TRONSPHONE: a 320x320 tron sheet's big-screen rows (the TRONS card's picture)
#include "../launcher/trons_page_core.h"  // S114 TRONSPHONE: the TRONS page's rules (roster, search, badge, card labels, picker purpose)
#include "../assets/view/video_player.h"  // S114 TRONSPHONE: the TRONS card's picture and PLAY (the Arena Viewer's player)
#include "../importer/importer_core.h"  // Session 98: the SUPERSTARS list (LoadPack / SavePack)
#include "../importer/screen_text.h"  // S110 SEAT-C: the count line, "not seated", the old pack's conversion line
#include "../assets/id_names.h"
#include "../music_core.h"  // Lane 286: what the phone's music player can play (shared with the game)
#include "music_mods.h"      // Lane 286: the MUSIC group's file rules (the PC launcher's, Windows-free)
#include "music_library.h"   // Lane 297: the song LIBRARY model (import worker, choices.txt, preview rule)
#include "../music_sdl_player.h"  // Lane 286: the SDL audio player; the launcher's preview plays through it (lane 297)
#include <atomic>
#include <thread>

namespace mlauncher {

namespace theme = launcher::theme;
namespace music_core = wwe2k14::music_core;
namespace music_sdl = wwe2k14::music_sdl;
namespace mods_home = launcher::mods_home;  // S112 MODSHOME
namespace tpage = wwe2k14::trons_page;      // S114 TRONSPHONE (trons_page.inc)
namespace tfiles = wwe2k14::tron_files;     // S114 TRONSPHONE
namespace tslots = wwe2k14::tron_slots_ui;  // S114 TRONSPHONE
namespace indonesian = launcher::indonesian;  // the Indonesian pack's install (Phase 2, distribution)
namespace driver_feed = wwe2k14::driver_feed;  // v0.6.0 (driver packs)

#ifdef WWE2K14_VERSION
constexpr const char* kVersion = WWE2K14_VERSION;  // android\VERSION
#else
constexpr const char* kVersion = "android-dev";
#endif

// (Session 98: MODS, the Arena Viewer's page, is numbered last so the --page numbers of the other pages stay as they were.
// The LIBRARY hub is appended after it for the same reason: --page 0..8 mean what they always meant.)
enum Page { kHome, kGameFiles, kGraphics, kTouch, kDlc, kWm30, kSaves, kHelp, kMods, kLibrary, kPageCount };
constexpr const char* kPageNames[kPageCount] = {"HOME",   "GAME FILES", "GRAPHICS", "TOUCH CONTROLS",
                                                "DLC",    "30 YEARS",   "SAVES",    "LOGS AND UPDATES", "MODS",
                                                "LIBRARY"};
// v0.6.2: the page titles in Indonesian (the launcher follows the language).
constexpr const char* kPageNamesId[kPageCount] = {"BERANDA", "FILE GAME", "GRAFIS", "KONTROL SENTUH",
                                                 "DLC",     "30 TAHUN",  "SAVE",   "LOG DAN UPDATE",   "MOD",
                                                 "PUSTAKA"};

// A disc image by its extension, any case.
inline bool IsIso(const fs::path& p) {
  std::string e = U8(p.extension());
  for (auto& c : e) c = char(std::tolower(static_cast<unsigned char>(c)));
  return e == ".iso";
}

// Headers are set in ALL CAPS (the game's own voice); ASCII only, so a name with an accent keeps it.
inline std::string UpperAscii(const char* s) {
  std::string o(s);
  for (char& c : o) c = char(std::toupper(static_cast<unsigned char>(c)));
  return o;
}

// The render size along one side: ceil(play * scale) in float32, as the host computes it (host_start.cpp) —
// a few stops land one line above nominal (60% -> 433, 120% -> 865); one line is invisible, do not special-case it.
// (RenderDrawHeight / RenderPercentFromDrawHeight / RenderScaleForPercent / ClampRenderPercent live in
// mobile_settings.h, shared with the in-game panel; this file uses those, it does not twin them.)
inline int RenderSizeFromHeight(int play_size, int draw_height) {
  const float scale = float(draw_height) / 720.0f;
  return int(std::ceil(float(play_size) * scale));
}

// The game's own menu chrome (work/ui-design-language.md, PROVEN from the decoded menu art): near-black panels,
// WWE red, white text, one gold. No rounded corners, no bevels, no gradients, no second red.
constexpr ImU32 kMenuRed = IM_COL32(203, 1, 0, 255);       // #CB0100, the red the game paints its menu blocks with
constexpr ImU32 kLineRed = IM_COL32(214, 0, 0, 255);       // #D60000, thin divider lines
constexpr ImU32 kHeaderRed = IM_COL32(231, 0, 0, 255);     // #E70000, header red (the held / brighter red)
constexpr ImU32 kCheckRed = IM_COL32(198, 0, 24, 255);     // #C60018, checkmarks
constexpr ImU32 kGold = IM_COL32(240, 161, 0, 255);        // #F0A100, progress / slider fill
constexpr ImU32 kTrackGray = IM_COL32(59, 59, 59, 255);    // #3B3B3B, slider track
constexpr ImU32 kGameBlack = IM_COL32(13, 13, 13, 255);    // #0D0D0D, panel black
constexpr ImU32 kMenuBlack = IM_COL32(18, 18, 19, 255);    // #121213, menu black
constexpr ImVec4 kGood{1, 1, 1, 1}, kBad{1, 0.35f, 0.3f, 1}, kDim{1, 1, 1, 0.62f};  // good = white, bad = red, dim = white at low alpha (the game dims by alpha, not by gray)

struct Texture {
  SDL_Texture* tex = nullptr;
  int w = 0, h = 0;
  void Reset() {
    if (tex) SDL_DestroyTexture(tex);
    tex = nullptr, w = h = 0;
  }
  ImTextureRef Ref() const { return ImTextureRef(ImTextureID(reinterpret_cast<intptr_t>(tex))); }
};

Texture MakeTexture(SDL_Renderer* r, const std::vector<uint8_t>& rgba, int w, int h,
                    SDL_BlendMode blend = SDL_BLENDMODE_BLEND) {
  Texture t;
  if (w <= 0 || h <= 0 || rgba.size() < size_t(w) * size_t(h) * 4) return t;
  t.tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);  // bytes R, G, B, A
  if (!t.tex) return t;
  SDL_UpdateTexture(t.tex, nullptr, rgba.data(), w * 4);
  SDL_SetTextureBlendMode(t.tex, blend);
  SDL_SetTextureScaleMode(t.tex, SDL_SCALEMODE_LINEAR);
  t.w = w, t.h = h;
  return t;
}

// New pixels for `t`: into the texture it has when the size matches (Session 72: no new texture per page change).
void SetPixels(SDL_Renderer* r, Texture& t, const std::vector<uint8_t>& rgba, int w, int h, SDL_BlendMode blend) {
  if (t.tex && t.w == w && t.h == h && rgba.size() >= size_t(w) * size_t(h) * 4) {
    SDL_UpdateTexture(t.tex, nullptr, rgba.data(), w * 4);
    return;
  }
  t.Reset();
  t = MakeTexture(r, rgba, w, h, blend);
}

// What the PC test build was asked to do (--page / --shot ...).
struct TestSteps {
  int page = -1, frames = 4, select = -1;
  bool music_busy = false;  // --music-busy: the shot does not wait for the conversion (a picture of the progress card)
  int music_play = -1;  // --music-play N: the MUSIC library's song N drawn as playing (no sound), for the picture sheets (lane 297)
  int mods_cat = -1;    // --mods-cat N: with --page 8, MODS opens on that category's page (mods_home_core.h Cat; S112 MODSHOME review)
  float scroll = 0;
  std::string shot;
  float tap_x = -1, tap_y = -1;  // --tap X,Y: a touch tap there (position, down, up in one batch) at the 3rd frame
  int quit_ms = 0;               // --quit-ms N: quit N ms after start
  bool check = false;            // --check: CHECK THIS PHONE at start (Session 73)
  bool diag_run = false;         // --diag-run: start the DIAGNOSTIC RUN at start (Session 95)
  bool share = false;            // --share-test: SHARE's zip and report, no share sheet, then quit (Session 73)
  std::string import_trons;      // --import-trons ZIP: IMPORT TRON PREVIEWS of this zip at start (Session 98)
};

class App {
 public:
  App(SDL_Window* window, SDL_Renderer* renderer, float ui) : window_(window), renderer_(renderer), ui_(ui) {}
  ~App() { StopSampler(); }
  // S105 A10: the thread sampler must end before the log it writes to (and before SDL / ImGui shut down).
  void StopSampler() {
    {
      std::lock_guard<std::mutex> lk(thr_mu_);
      thr_stop_ = true;
    }
    thr_cv_.notify_all();
    if (thr_cpu_.joinable()) thr_cpu_.join();
  }

  void Start(const TestSteps& test) {
    test_ = test;
    files_ = platform::FilesDir();
    logs_ = platform::LogsDir();  // the logs folder: logs/ under the data root
    uf_ = platform::GetUserFolder();  // S113 ANDSTORE: the player's files folder
    std::error_code ec;
    fs::create_directories(logs_, ec);
    log_.open(logs_ / "launcher.log", std::ios::trunc);
    Log("wwe2k14 phone launcher %s on %s, files %s, logs %s, ui scale %.2f", kVersion, platform::Name(), U8(files_).c_str(),
        U8(logs_).c_str(), ui_);
    Log("user folder: %s %s (saves %s)", uf_.state.c_str(), U8(uf_.root).c_str(), U8(uf_.saves).c_str());
    s_ = LoadSettings(SettingsPath());
    if (!s_.resolution_note.empty()) Log("settings: %s", s_.resolution_note.c_str());
    if (!s_.tier_defaults_applied) {  // Session 95: once per file (a first run, or a file from before the key): AUTO is LOW on a phone, so LOW's starting crowd goes into the slider
      s_.tier_defaults_applied = true;
      const bool low = s_.quality_tier != 2, moved = low && ApplyLowStart(s_);
      Log("settings: tier %s starting values applied once: crowd %d%% (%s)", low ? "LOW" : "STANDARD", s_.crowd_density,
          moved ? "moved from 100%" : "unchanged");
      Save();
    }
    if (!s_.low30_applied && s_.quality_tier != 2) {  // v0.6.8: once per LOW file (a first run, or a file from before the key): LOW starts at 30 fps (run 020: 60 holds ~85 s, then 25-58 fps with dynamic resolution at its floor). A rate the player picked stays (ApplyLow30); STANDARD never consumes the flag, so a later switch to LOW still gets the default.
      s_.low30_applied = true;
      const bool moved = ApplyLow30(s_);
      Log("settings: LOW 30 fps default applied once: frame_rate %d fps_lock %d (%s)", s_.frame_rate, s_.fps_lock,
          moved ? "moved from 60/unlocked" : "unchanged");
      Save();
    }
    ScanDrivers();
    CheckDriver();
    for (const auto& d : kDrivers) driver_bundled_.push_back(DriverBundled(d.file));
    if (!driver_ask_.empty()) page_ = kGraphics;  // Session 73: the question at the top of GRAPHICS
    else if (uf_.state == "unasked" || uf_.state == "lost") page_ = kSaves;  // S113 ANDSTORE: where the player's files live (SAVES' first group)
    RefreshGame();
    ResumeAfterPrecompile();  // Session 93
    ResumeAfterRestart();     // v0.6.0: the settings panel's restart asked to play again
    ResumeAfterDiag();        // Session 95
    ResumeAfterTrons();       // Session 98 (BUILD TRON PREVIEWS)
    // The SDK's game log is created beside the working folder, which is the data root, so it lands in logs/
    // directly. What still needs sweeping over, before the ladder reads the logs, is the game logs left behind
    // in the old logs home (0/WWE2K14/logs, no space, platform::LegacyLogsDir). Not while the game is still running (the
    // tron export case): the game writes its log as it goes.
    if (!platform::GameAlive()) {
      const auto swept = logs_sweep::SweepGameLogs(platform::LegacyLogsDir(), logs_);
      if (swept.moved || swept.copied)
        Log("logs: swept %d game log(s) to %s (%d copied, %d kept)", swept.moved + swept.copied, U8(logs_).c_str(),
            swept.copied, swept.kept);
    }
    // Session 73: how the last game run ended (src\blackbox.h; LauncherActivity wrote Android's reason first).
    last_run_ = check::LastRun(logs_, -1, Ind());
    if (!last_run_.empty()) {
      Log("last game run: %s", last_run_.c_str());
      ShowToast(trons_toast_.empty() ? last_run_ : trons_toast_ + "\n" + last_run_, 12000);  // (Session 98: both after a tron export)
    } else if (!trons_toast_.empty()) {
      ShowToast(trons_toast_, 8000);
    }
    LadderStart();  // Session 95 (LADDER)
    // Session 168 (log rotation): fold a logs folder from before rotation into current + _prev +
    // crash_* (the test phone held 223 files / 164 MB of sessions 001-083). After the sweep, the
    // diagnostic resume and the ladder, which read the sessions under their old names; never while
    // the game is running (it writes its log as it goes). Play() rotates the current session down
    // to _prev / crash_* when the next session starts.
    if (!platform::GameAlive()) {
      const auto folded = log_rotation::PruneBacklog(logs_);
      if (folded.demoted || folded.sessions_deleted)
        Log("logs: rotation folded the folder: %d demoted to _prev, %d old session(s) deleted, %.1f MB freed",
            folded.demoted, folded.sessions_deleted, double(folded.bytes_freed) / 1048576.0);
    }
    {  // S168: the editor marker's presence, in the launcher log the report zip always carries - a
       // missing touch_editor.txt was silent before, so a zip could not say whether the editor ran.
      std::error_code tec;
      const fs::path marker = logs_ / "touch_editor.txt";
      if (fs::is_regular_file(marker, tec))
        Log("touch editor marker: %s (%llu bytes)", U8(marker).c_str(),
            static_cast<unsigned long long>(fs::file_size(marker, tec)));
      else
        Log("touch editor marker: none in %s yet (the editor has not left a line, or its write failed)",
            U8(logs_).c_str());
    }
    if (s_.check_updates && (test_.shot.empty() || std::getenv("WWE2K14_UPDATE_FILE")) && !test_.share) CheckUpdate();
    if (test_.check) RunCheck();
    if (test_.diag_run) StartDiag();
    if (test_.share) ShareLogs(false);
    if (test_.page >= 0 && test_.page < kPageCount) page_ = Page(test_.page);
    if (page_ == kMods && test_.mods_cat >= 0) mods_cat_ = test_.mods_cat;  // S112 MODSHOME review: a shot of a category page (an unknown one: the home)
    if (page_ == kSaves) ScanSaves();
    if (page_ == kTouch) ReadTouchLayout();
    if (test_.select >= 0) wm30_pick_ = test_.select;
    {  // Session 98 (review of the zip import): a kill in the middle of an import's swap must not lose both sets of previews
      std::error_code ec;
      if (!fs::exists(TronsPendingPath(), ec)) tron_zip::Recover(TronsDir());
    }
    if (!test_.import_trons.empty()) StartTronZipImport(test_.import_trons, U8(fs::u8path(test_.import_trons).filename()));
    launch_settings_ = s_;  // the settings this launch started with: APPLY & PLAY shows while a restart-required
                            // setting differs from them (a texture-filter change alone never shows it: it applies live)
#if !defined(_WIN32)
    // S105 A10: which thread holds a core, one "threads:" line every 10 s (the report's Threads section reads it). Its own thread: the
    // frame loop sleeps when idle, so a log from there would never fire exactly when a spin is hiding in SDL's wait. Sleeps on a condition
    // variable between readings (one read of /proc/self/task per window).
    thr_cpu_ = std::thread([this] {
      wwe2k14::NameThread(L"mob_thread_cpu");
      wwe2k14::thread_cpu::Meter meter;
      wwe2k14::thread_cpu::Window w;
      wwe2k14::thread_cpu::StepNow(meter, double(SDL_GetTicks()) / 1000.0, w);  // the baseline
      while (true) {
        std::unique_lock<std::mutex> lk(thr_mu_);
        if (thr_cv_.wait_for(lk, std::chrono::seconds(10), [this] { return thr_stop_; })) return;
        lk.unlock();
        // (a paused launcher still takes the reading, so the baseline stays current, but writes no line: ~144 KB an hour for nothing)
        if (wwe2k14::thread_cpu::StepNow(meter, double(SDL_GetTicks()) / 1000.0, w) && !backgrounded_.load())
          Log("threads: %s", wwe2k14::thread_cpu::Format(w).c_str());
      }
    });
#endif
  }

  // One frame. Returns false once the PC test's screenshot is saved.
  bool Frame() {
    for (platform::Event e; platform::PollEvent(e);) OnEvent(e);
    DiagFrame();  // Session 95
    TronsPoll();  // Session 98: a tron export running behind the launcher
    PollTronZipImport();  // Session 98 (IMPORT TRON PREVIEWS)
    PollStars();  // Session 101: the superstars pack built before a PLAY
    PollMusic();  // Lane 297: the song library's worker, the preview player
    TronsPageTick();  // S114 TRONSPHONE: the TRONS card's picture and PLAY (trons_page.inc)
    // Session 93 (M6 step 2): the shader precompile has just ended and brought us back: the PLAY it was for goes on (after a
    // few frames, so the launcher is up and the platform is ready for the activity switch). v0.6.0: the same slot serves the
    // settings panel's restart (ResumeAfterRestart below): its PLAY goes on the same way, but without the precompile skip.
    if (resume_play_ && ++resume_frames_ > 3) {
      resume_play_ = false;
      precompile_skip_once_ = resume_skip_precompile_;
      Play(resume_wm30_);
      precompile_skip_once_ = false;  // (a card that stopped the Play must not leave the skip behind: PLAY ANYWAY would start the precompile again)
      if (disk_card_) skip_precompile_after_card_ = true;
    }
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 size = io.DisplaySize;
    SDL_Rect safe{0, 0, int(size.x), int(size.y)};
    SDL_GetWindowSafeArea(window_, &safe);  // the camera hole / rounded corners / navigation bar
    safe_min_ = ImVec2(float(safe.x), float(safe.y));
    safe_max_ = ImVec2(float(safe.x + safe.w), float(safe.y + safe.h));
    if (safe.w <= 0 || safe.h <= 0) safe_min_ = ImVec2(0, 0), safe_max_ = size;
    landscape_ = size.x > size.y;

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    drag_cancelled_ = false;  // (S112 LAUNCHOPT review: the page's TouchScroll sets it; HOME has none, so the card's CANCEL never reads a left page's drag)
    if (page_ == kHome) HomePage(size);
    else SectionPage(size);
    DrawTabBar(size);  // Generals-shaped: the five tabs, always there (work/launcher-redesign-report.md); the sidebar is gone
    Toast(size);
    ImGui::End();
    MusicProgressCard(size);  // lane 297
    LogoLightbox(size);       // S113 ANDLOGO: a tapped logo, larger
    if (page_ == kHome || disk_card_ || stars_card_) DrawCard(size);  // Session 95 (LADDER); Session 101: the superstars build
    return true;
  }

  // Android's Back, Escape on the PC: closes the sidebar, else one press from any section to the main page, else
  // leaves the app. A second Back within 250 ms is the same press arriving twice (Android's back callback and SDL's
  // Back key; Jarrod, 2026-10-28: "Should only take one back input").
  void Back() {
    const uint64_t now = SDL_GetTicks();
    if (now - last_back_ < 250) return;
    last_back_ = now;
    if (lg_box_ >= 0) lg_box_ = -1;  // S113 ANDLOGO: closes the logo lightbox first
    else if (page_ == kMods && mods_cat_ >= 0) OpenModsCategory(-1);  // S112 MODSHOME: a MODS category page -> the MODS home
    else if (IsLibraryPage(page_) && page_ != kLibrary) GoPage(kLibrary);  // a content page -> the LIBRARY hub
    else if (page_ != kHome) GoPage(kHome);
    else platform::Quit();
  }

  const TestSteps& test() const { return test_; }
  const char* PageName() const { return kPageNames[page_]; }

  // The launcher follows the picked language at once (the in-game panel's pattern, ingame_panel.h):
  // every user-facing string goes through T(en, id), and T reads s_.language on each call, so the
  // moment the LANGUAGE row is picked the next frame already draws Indonesian. Other languages keep
  // English; only Indonesian is added. Log lines never go through T.
  bool Ind() const { return s_.language == 16; }
  const char* T(const char* en, const char* id) const { return Ind() ? id : en; }

  // Session 72: the next frame must come at once: ImGui still holds input it has not used (it
  // spreads a tap's finger position, down and up over three frames), or a gamepad button is held (the menus repeat).
  bool Busy() const {
    if (tronzip_ && !tronzip_->done) return true;  // Session 98: the import's progress bar moves
    if (MusicBusy()) return true;  // Lane 297: a preview's bars move, a song converts
    if (stars_job_) return true;  // Session 101 (review B1): the superstars build's bar moves, and its end starts the game / shows the card
    if (tp_playing_ || tp_thumb_wait_) return true;  // S114 TRONSPHONE: the TRONS card plays, or its picture is on the way
    if (scroll_.Moving()) return true;  // S112 SCROLLFEEL: a flung page moves on after the finger lifts
    if (notes_scroll_.Moving() || log_scroll_.Moving()) return true;  // a flung notes box / log viewer moves on the same way
    if (ImGui::GetCurrentContext()->InputEventsQueue.Size > 0) return true;
    for (int k = ImGuiKey_GamepadStart; k <= ImGuiKey_GamepadRStickDown; ++k)
      if (ImGui::IsKeyDown(ImGuiKey(k))) return true;
    return false;
  }
  // How long the launcher may sleep with no input: until the note at the bottom goes, else until the next event (-1).
  int IdleWaitMs() const {
    const uint64_t now = SDL_GetTicks();
    if (!toast_.empty() && now <= toast_until_) return int(toast_until_ - now) + 1;
    return -1;
  }

  void Log(const char* fmt, ...) {
    char buf[2048];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    SDL_Log("wwe2k14 launcher: %s", buf);
    char at[24];
    std::snprintf(at, sizeof(at), "%8.3f ", double(SDL_GetTicks()) / 1000.0);  // seconds since the launcher started
    std::lock_guard<std::mutex> lk(log_mu_);  // S105 A10: the thread sampler logs too
    if (log_) log_ << at << buf << "\n", log_.flush();
  }

  // The log viewer's read: the launcher log's tail (the last ~120 lines / 64 KB), newest at the bottom.
  void ReadLauncherLog() {
    log_view_.clear();
    std::ifstream in(logs_ / "launcher.log", std::ios::binary);
    if (!in) {
      log_view_ = Ind() ? "Log launcher tidak bisa dibuka." : "The launcher log could not be opened.";
      return;
    }
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    const std::streamoff tail = std::max<std::streamoff>(0, size - 65536);
    in.seekg(tail);
    std::string all((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (tail > 0) {  // start at the first whole line of the tail
      const size_t nl = all.find('\n');
      if (nl != std::string::npos) all.erase(0, nl + 1);
    }
    size_t total = 0;
    for (char c : all)
      if (c == '\n') ++total;
    if (total > 120) {  // keep the last 120 lines
      size_t cut = 0;
      for (size_t i = 0; i < total - 120; ++i) cut = all.find('\n', cut) + 1;
      all.erase(0, cut);
    }
    log_view_ = all;
  }

  // The renderer lost its textures (Android may drop the GL context while the app is in the background).
  void DeviceReset() {
    bg_.Reset(), logo_.Reset(), gfont_tex_.Reset();
    for (Band& b : bands_) b.tex.Reset(), b.made = false;
    for (auto& kv : thumbs_) kv.second.Reset();
    thumbs_.clear();
    LogoTexturesReset();  // S113 ANDLOGO
    ModsHomeReset();      // S112 MODSHOME: the tiles' picture is made again at the next draw
    TronsPageReset();     // S114 TRONSPHONE: the TRONS card's picture
    font_tried_ = logo_tried_ = false;
  }

 private:
  float D(float v) const { return v * ui_; }  // density-independent pixels -> ImGui's

  fs::path SettingsPath() const { return files_ / "launcher_settings.json"; }
  // One canonical root: files_ and uf_.root are the same folder (UserFolder.java decides it: the game
  // folder, a folder the player picked, or 0/WWE 2K14 while no game folder is known), and logs_ is its
  // logs/ subfolder. Every working path below is derived from files_/logs_/uf_ at call time, so
  // ReloadUserFolder refreshing those three moves them all; there is no second home to write into.
  fs::path DlcDir() const { return uf_.root / "dlc"; }
  fs::path UsbGameDir() const { return uf_.root / "game"; }
  // The game's save folder (GameActivity passes the same one as --user_data_root): <root>/saves.
  fs::path SaveDir() const { return uf_.saves; }
  // Session 98 (importer review): the Superstar Importer edits this file's "superstars" key; every save reads it first (sync = false
  // only right after this launcher's own USE MY SUPERSTARS toggle, whose new value must win).
  void Save(bool sync = true) {
    if (sync) SyncSuperstarsKey(true);
    if (!SaveSettings(SettingsPath(), s_)) Log("settings: could not write %s", U8(SettingsPath()).c_str());
  }
  // When the app comes back to the front (Revisit: a stat; the key is read when the file changed), before every save and every game
  // launch (MakeContext). (S112 LAUNCHOPT: it was stat'ed on every drawn frame.)
  fs::file_time_type stars_key_time_{};
  void SyncSuperstarsKey(bool force = false) {
    std::error_code ec;
    const fs::file_time_type t = fs::last_write_time(SettingsPath(), ec);
    if (ec || (!force && t == stars_key_time_)) return;
    stars_key_time_ = t;
    try {
      std::ifstream f(SettingsPath(), std::ios::binary);
      if (!f) return;
      const nlohmann::json j = nlohmann::json::parse(f);
      if (j.is_object() && j.contains("superstars") && j["superstars"].is_boolean()) s_.superstars = j["superstars"].get<bool>();
    } catch (...) {
    }
  }

  void GoPage(Page p) {
    if (p != page_) Log("page: %s", kPageNames[p]);
    page_ = p;
    scroll_reset_ = true;
    if (p == kDlc && !dlc_scanned_) ScanDlc();
    if (p == kSaves) ScanSaves();
    if (p == kTouch) ReadTouchLayout();
    if (p == kMods) mods_cat_ = -1, ModsReadAgain();  // S112 LAUNCHOPT: the MODS page's folders are read when it opens (launcher_revisit.inc); S112 MODSHOME: on its home
    if (p == kLibrary) {  // the hub's cards show live counts: the folders are read when it opens, as the pages do
      if (!dlc_scanned_) ScanDlc();
      ScanSaves();
      mods_summary_checked_ = {};
    }
  }

  // The LIBRARY hub's pages: the hub itself and the five content pages it opens (a tab bar tap on LIBRARY
  // returns to the hub; Back from a content page returns to the hub too).
  static bool IsLibraryPage(Page p) {
    return p == kLibrary || p == kGameFiles || p == kDlc || p == kMods || p == kWm30 || p == kSaves;
  }

  // ---------------------------------------------------------------- game files
  // The picked file wins; else <files>/game over USB (default.xex there = an extracted copy, else the first .iso).
  void RefreshGame() {
    read_path_.clear(), address_.clear(), game_from_usb_ = false;
    game_error_.clear();
    if (!s_.game_uri.empty()) {
      read_path_ = platform::OpenGameFile(s_.game_uri);
      if (read_path_.empty())
        game_error_ = T("The chosen file can't be opened or read in place (moved, deleted, on a removed card, or in a cloud folder: copy it to the phone's own storage and choose it again)",
                        "File yang dipilih tidak bisa dibuka atau dibaca di tempatnya (dipindah, dihapus, di kartu yang sudah dilepas, atau di folder cloud: salin ke penyimpanan HP sendiri lalu pilih lagi)");
      else address_ = s_.game_uri;
    }
    if (read_path_.empty()) {
      std::error_code ec;
      fs::path usb;
      if (fs::is_regular_file(UsbGameDir() / "default.xex", ec)) usb = UsbGameDir();
      else
        for (const auto& e : fs::directory_iterator(UsbGameDir(), ec))
          if (e.is_regular_file(ec) && IsIso(e.path())) {
            usb = e.path();
            break;
          }
      if (!usb.empty()) read_path_ = address_ = U8(usb), game_from_usb_ = true;
    }
    files_reader_.SetRoot(fs::u8path(read_path_));
    game_ok_ = !read_path_.empty() && files_reader_.Exists("default.xex");
    game_is_image_ = files_reader_.is_image();  // (S112 FRAMEIOCLEAR) GAME FILES shows it; it stat'ed the root every frame
    if (!read_path_.empty() && !game_ok_)
      game_error_ = files_reader_.image_error().empty()
                          ? T("No default.xex in these game files", "Tidak ada default.xex di file game ini")
                          : T("Not a readable disc image: ", "Bukan disc image yang bisa dibaca: ") + files_reader_.image_error();
    Log("game files: %s (%s) %s", read_path_.empty() ? "none" : read_path_.c_str(),
        game_from_usb_ ? "USB folder" : "picked", game_ok_ ? "ok" : game_error_.c_str());
    font_tried_ = false, gfont_tex_.Reset();
    wm30_ = {}, wm30_pick_ = -1;
    RefreshIndonesianNote();  // (the LANGUAGE group's line follows the game folder)
  }

  // ---------------------------------------------------------------- menu font (game_font.h) and pictures
  void LoadMenuFont() {
    if (font_tried_) return;
    font_tried_ = true;
    if (!game_ok_ || !launcher::LoadGameFont(files_reader_, gfont_)) {
      Log("menu font: not in the game files; using the fallback");
      return;
    }
    gfont_tex_ = MakeTexture(renderer_, launcher::DecodeBc3(gfont_.bc3, gfont_.sheet_w, gfont_.sheet_h),
                             gfont_.sheet_w, gfont_.sheet_h);
    gfont_.bc3 = {};
    Log("menu font: the game's font000 (%zu glyphs)", gfont_.glyphs.size());
  }

  static uint32_t NextCodepoint(const char*& p) {
    const auto c = static_cast<unsigned char>(*p++);
    if (c < 0x80) return c;
    const int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    uint32_t cp = c & (0x3Fu >> extra);
    for (int i = 0; i < extra && (static_cast<unsigned char>(*p) & 0xC0) == 0x80; ++i) cp = cp << 6 | (*p++ & 0x3F);
    return cp;
  }
  ImVec2 MenuTextSize(float px, const char* text) {
    LoadMenuFont();
    if (gfont_tex_.tex) {
      const float k = px / gfont_.cell;
      float w = 0;
      for (const char* p = text; *p;) {
        const auto it = gfont_.glyphs.find(NextCodepoint(p));
        w += (it != gfont_.glyphs.end() ? it->second.w : gfont_.cell * 0.33f) * k;
      }
      return ImVec2(w, px);
    }
    ImGui::PushFont(menu_font_, px * 0.8f);
    const ImVec2 sz = ImGui::CalcTextSize(text);
    ImGui::PopFont();
    return ImVec2(sz.x, px);
  }
  void MenuTextRaw(ImDrawList* dl, ImVec2 pos, float px, ImU32 col, const char* text) {
    LoadMenuFont();
    if (!gfont_tex_.tex) {
      ImGui::PushFont(menu_font_, px * 0.8f);
      dl->AddText(ImVec2(pos.x, pos.y + px * 0.08f), col, text);
      ImGui::PopFont();
      return;
    }
    const float k = px / gfont_.cell, iw = 1.f / float(gfont_.sheet_w), ih = 1.f / float(gfont_.sheet_h);
    float x = std::floor(pos.x);
    const float y = std::floor(pos.y);
    for (const char* p = text; *p;) {
      const auto it = gfont_.glyphs.find(NextCodepoint(p));
      if (it == gfont_.glyphs.end()) {
        x += gfont_.cell * 0.33f * k;
        continue;
      }
      const launcher::GameFont::Glyph& g = it->second;
      dl->AddImage(gfont_tex_.Ref(), ImVec2(x, y), ImVec2(x + g.w * k, y + g.h * k), ImVec2(g.x * iw, g.y * ih),
                   ImVec2((g.x + g.w) * iw, (g.y + g.h) * ih), col);
      x += g.w * k;
    }
  }
  void MenuText(ImDrawList* dl, ImVec2 pos, float px, ImU32 col, const char* text) {
    const float o = std::max(1.f, px * 0.06f);
    MenuTextRaw(dl, ImVec2(pos.x + o, pos.y + o), px, IM_COL32(0, 0, 0, 190), text);
    MenuTextRaw(dl, pos, px, col, text);
  }

  // The logo (assets\launcher\wwe2k14_logo.png: in the APK's assets, next to the PC test exe), at most `width` wide.
  ImVec2 DrawLogo(ImDrawList* dl, ImVec2 center_top, float width) {
    if (!logo_tried_) {
      logo_tried_ = true;
      SDL_Surface* s = SDL_LoadPNG("wwe2k14_logo.png");
      if (!s) {
        const char* base = SDL_GetBasePath();
        if (base) s = SDL_LoadPNG((std::string(base) + "wwe2k14_logo.png").c_str());
      }
      if (s) {
        if (SDL_Surface* c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_ABGR8888)) {
          logo_px_.assign(static_cast<uint8_t*>(c->pixels), static_cast<uint8_t*>(c->pixels) + size_t(c->pitch) * c->h);
          logo_w_ = c->w, logo_h_ = c->h;
          if (c->pitch != c->w * 4) logo_px_.clear();  // ABGR8888 rows are packed; anything else is unexpected
          SDL_DestroySurface(c);
        }
        SDL_DestroySurface(s);
      }
      if (logo_px_.empty()) Log("logo: wwe2k14_logo.png not found (%s)", SDL_GetError());
    }
    if (logo_px_.empty()) {
      const float px = std::min(width / 6.f, D(64));
      const ImVec2 ts = MenuTextSize(px, "WWE 2K14");
      MenuText(dl, ImVec2(center_top.x - ts.x / 2, center_top.y), px, IM_COL32_WHITE, "WWE 2K14");
      return ts;
    }
    const int w = std::clamp(int(width) / 8 * 8, 16, logo_w_);
    const int h = std::max(1, int(std::lround(double(logo_h_) * w / logo_w_)));
    if (!logo_.tex || logo_.w != w)
      logo_.Reset(), logo_ = MakeTexture(renderer_, w == logo_w_ ? logo_px_ : theme::Resample(logo_px_.data(), logo_w_, logo_h_, w, h), w, h);
    const ImVec2 p(std::floor(center_top.x - w / 2.f), std::floor(center_top.y));
    dl->AddImage(logo_.Ref(), p, ImVec2(p.x + float(w), p.y + float(h)));
    return ImVec2(float(w), float(h));
  }

  // The dots: one opaque picture for the whole screen, made once per screen size. The black band: a picture of just its
  // box, blended over the dots (theme::PanelPicture), one kept for the main page and one for the sections, so a page
  // change remakes at most a header-sized picture. Session 72: before, every page change remade the whole screen's
  // picture (1440 x 3168 on Jarrod's phone, 18 MB) and a new texture for it.
  enum BandSlot { kBandHome, kBandSection, kBandSlots };
  void DrawBackground(ImVec2 size, const theme::Panel& p, BandSlot slot) {
    const int w = int(size.x), h = int(size.y);
    if (w <= 0 || h <= 0) return;
    const float dpi = ui_ * 0.9f;
    if (!bg_.tex || bg_.w != w || bg_.h != h) {
      const uint64_t t0 = SDL_GetTicksNS();
      SetPixels(renderer_, bg_, theme::Background(w, h, dpi, theme::Panel{}, theme::kGamePalette), w, h, SDL_BLENDMODE_NONE);
      Log("background: %d x %d made in %.1f ms", w, h, double(SDL_GetTicksNS() - t0) / 1e6);
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (bg_.tex) dl->AddImage(bg_.Ref(), ImVec2(0, 0), ImVec2(float(w), float(h)));
    Band& b = bands_[slot];
    const std::array<float, 8> key{size.x, size.y, p.x0, p.y0, p.w, p.h, p.slant, p.straight_left ? 1.f : 0.f};
    if (!b.made || key != b.key) {
      int bw = 0, bh = 0;
      const std::vector<uint8_t> px = theme::PanelPicture(w, h, dpi, p, b.x, b.y, bw, bh, theme::kGameBandPalette);
      if (bw > 0 && bh > 0) SetPixels(renderer_, b.tex, px, bw, bh, SDL_BLENDMODE_BLEND);
      else b.tex.Reset();
      b.key = key, b.made = true;
    }
    if (b.tex.tex)
      dl->AddImage(b.tex.Ref(), ImVec2(float(b.x), float(b.y)), ImVec2(float(b.x + b.tex.w), float(b.y + b.tex.h)));
  }

  // A slanted button (the PC's PLAY GAME tile): flat WWE red #CB0100, white rim, the label in the menu font,
  // shrunk to fit. Flat, like the game's own menu pieces: no gradient, no rounding.
  bool SlantButton(const char* label, ImVec2 pos, ImVec2 size, bool enabled, float font_px) {
    const float sk = size.y * 0.22f;
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginDisabled(!enabled);
    const bool pressed = ImGui::InvisibleButton(label, size);
    ImGui::EndDisabled();
    const bool held = enabled && ImGui::IsItemActive();
    ImU32 fill = kMenuRed;
    if (!enabled) fill = IM_COL32(59, 59, 59, 255);
    else if (held) fill = kHeaderRed;
    const ImVec2 q[4] = {{pos.x + sk, pos.y}, {pos.x + size.x, pos.y}, {pos.x + size.x - sk, pos.y + size.y},
                         {pos.x, pos.y + size.y}};
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddConvexPolyFilled(q, 4, fill);
    dl->AddPolyline(q, 4, enabled ? IM_COL32_WHITE : IM_COL32(150, 150, 156, 255), ImDrawFlags_Closed, D(2.5f));
    const std::string text(label, ImGui::FindRenderedTextEnd(label));
    ImVec2 ts = MenuTextSize(font_px, text.c_str());
    const float room = size.x - 2 * sk - D(12);
    if (ts.x > room) font_px *= room / ts.x, ts = MenuTextSize(font_px, text.c_str());
    MenuText(dl, ImVec2(pos.x + (size.x - ts.x) / 2, pos.y + (size.y - ts.y) / 2), font_px,
             enabled ? IM_COL32_WHITE : IM_COL32(170, 170, 176, 255), text.c_str());
    return pressed;
  }

  // ---------------------------------------------------------------- the main page
  // Portrait: the logo, PLAY and three status cards on the black band below. Landscape: the band on the left (the PC
  // launcher's sidebar) with the cards, the logo and PLAY on the right.
  void HomePage(ImVec2 size) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // Generals-shaped home (work/launcher-redesign-report.md): the hero, then three status cards (GAME FILES,
    // MODS, UPDATES) — the sections live on the five tabs below, not in a row list. The cards are D(84) tall,
    // D(10) apart; a phone on its side is ~410 dp tall, so in landscape they shrink to fit above the tab bar.
    float card_h = D(84);
    const float card_gap = D(10);
    if (landscape_) {
      const float avail = (safe_max_.y - TabBarHeight()) - safe_min_.y;
      card_h = std::clamp((avail - 2 * card_gap) / 3, D(56), D(84));
    }
    const float cards_h = 3 * card_h + 2 * card_gap;
    theme::Panel band;
    ImVec2 hero_min, hero_max;  // where the logo and PLAY go
    if (landscape_) {
      band.x0 = 0, band.y0 = 0, band.h = size.y, band.straight_left = true;
      band.w = std::min(size.x * 0.46f, D(430)) + safe_min_.x;
      band.slant = std::min(band.h * 0.16f, band.w * 0.25f);
      hero_min = ImVec2(band.w, safe_min_.y), hero_max = ImVec2(safe_max_.x, safe_max_.y - TabBarHeight());
    } else {
      const float list_h = cards_h + D(100);
      band.x0 = 0, band.straight_left = true, band.h = list_h + (size.y - safe_max_.y) + D(48);
      band.y0 = size.y - band.h, band.w = size.x, band.slant = 0;
      hero_min = safe_min_, hero_max = ImVec2(safe_max_.x, band.y0);
    }
    DrawBackground(size, band, kBandHome);
    // The band is the game's black plate, so its edges are red rules, not white lines: the top edge leans in
    // portrait (a dark wedge over its right end), the leaning edge in landscape.
    if (!landscape_) {
      const ImVec2 wedge[3] = {{size.x * 0.35f, band.y0 - 1}, {size.x + 1, band.y0 - 1}, {size.x + 1, band.y0 + D(40)}};
      dl->AddTriangleFilled(wedge[0], wedge[1], wedge[2], IM_COL32(17, 18, 21, 255));
      dl->AddLine(ImVec2(0, band.y0 + D(1)), ImVec2(size.x * 0.35f, band.y0 + D(1)), kLineRed, D(2));
      dl->AddLine(ImVec2(size.x * 0.35f, band.y0 + D(1)), ImVec2(size.x, band.y0 + D(41)), kLineRed, D(2));
    } else {
      dl->AddLine(ImVec2(band.x0 + band.w, band.y0), ImVec2(band.x0 + band.w - band.slant, band.y0 + band.h), kLineRed,
                  D(2));
    }

    // The hero: logo, PLAY, the game files' state. APPLY & PLAY sits under PLAY while a restart-required setting
    // differs from the launch's (it saves and starts the game with the new settings).
    const float hw = hero_max.x - hero_min.x, hh = hero_max.y - hero_min.y;
    const float play_h = D(76), play_w = std::min(hw - D(48), D(420));
    const bool apply = RestartSettingsChanged();
    const float apply_h = apply ? D(64) : 0;
    const float apply_extra = apply ? apply_h + D(10) + ImGui::GetTextLineHeight() : 0;
    const float byline_extra = logo_px_.empty() ? 0 : D(22);  // the gold port byline under BY JARRODFENG
    const float logo_w =
        std::min({hw - D(56), D(560), (hh - play_h - D(110) - byline_extra - apply_extra) * 1280.f / 617.f});
    const float logo_h = logo_px_.empty() ? D(64) : logo_w * float(logo_h_ > 0 ? logo_h_ : 617) / float(logo_w_ > 0 ? logo_w_ : 1280);
    const float block = logo_h + D(28) + byline_extra + play_h + D(14) + apply_extra + ImGui::GetTextLineHeight();
    float y = hero_min.y + std::max(D(16), (hh - block) / 2);
    DrawLogo(dl, ImVec2(hero_min.x + hw / 2, y), logo_w);
    if (!logo_px_.empty()) {  // Session 81 (Jarrod): the byline where the PC launcher has it, under "2K14"
      const char* by = "BY JARRODFENG";
      const float px = D(15), cx = hero_min.x + hw / 2 - logo_w / 2 + logo_w * 0.655f;
      MenuText(dl, ImVec2(cx - MenuTextSize(px, by).x / 2, y + logo_h * 0.69f), px, IM_COL32(255, 255, 255, 150), by);
      // The port is UnknuwProjects' own work, branded "Mod by UNKNUW": its name sits under Jarrod's, in the game's gold.
      // Jarrod's byline stays — the recomp is his, and the BSD notice keeps his name.
      const char* port = "MOD BY UNKNUW";
      MenuText(dl, ImVec2(cx - MenuTextSize(D(13), port).x / 2, y + logo_h * 0.69f + D(20)), D(13),
               IM_COL32(240, 161, 0, 230), port);
    }
    y += logo_h + D(28) + byline_extra;
    if (SlantButton(T("PLAY", "MAIN"), ImVec2(hero_min.x + (hw - play_w) / 2, y), ImVec2(play_w, play_h), !TronZipRunning(), D(44))) Play();
    y += play_h + D(14);
    if (apply) {
      if (SlantButton(T("APPLY & PLAY", "TERAPKAN & MAIN"), ImVec2(hero_min.x + (hw - play_w) / 2, y), ImVec2(play_w, apply_h),
                      game_ok_ && !TronZipRunning(), D(32)))
        Play();
      y += apply_h + D(4);
      const char* ap = T("New settings apply when the game starts", "Pengaturan baru berlaku saat game dimulai");
      const ImVec2 ts = ImGui::CalcTextSize(ap);
      ImGui::SetCursorScreenPos(ImVec2(hero_min.x + (hw - std::min(ts.x, hw)) / 2, y));
      ImGui::PushStyleColor(ImGuiCol_Text, kDim);
      ImGui::TextUnformatted(ap);
      ImGui::PopStyleColor();
      y += ImGui::GetTextLineHeight() + D(6);
    }
    {
      const std::string st = game_ok_ ? std::string(T("Game files: ", "File game: ")) + GameName()
                                    : T("Choose your game files to play", "Pilih file game kamu untuk bermain");
      const ImVec2 ts = ImGui::CalcTextSize(st.c_str());
      ImGui::SetCursorScreenPos(ImVec2(hero_min.x + (hw - std::min(ts.x, hw)) / 2, y));
      ImGui::PushStyleColor(ImGuiCol_Text, game_ok_ ? kDim : kBad);
      ImGui::TextUnformatted(st.c_str());
      ImGui::PopStyleColor();
    }

    // The cards: GAME FILES, MODS, UPDATES — each with a one-line summary of what is there (Generals' Home).
    // Portrait: stacked on the band under the hero, below the band's leaning red edge. Landscape: stacked in
    // the band on the left, the hero on the right.
    const std::string game_summary =
        game_ok_ ? std::string(T("Ready: ", "Siap: ")) + GameName() : std::string(T("No game files yet", "Belum ada file game"));
    std::string update_summary;
    ImVec4 update_color = kDim;
    switch (update_.state) {
      case launcher::UpdateInfo::kChecking: update_summary = T("Checking...", "Memeriksa..."); break;
      case launcher::UpdateInfo::kLatest: update_summary = T("No newer release", "Tidak ada rilis yang lebih baru"); break;
      case launcher::UpdateInfo::kFailed: update_summary = T("Update check failed", "Pemeriksaan update gagal"); update_color = kBad; break;
      case launcher::UpdateInfo::kAvailable:
        update_summary = std::string(T("New release: ", "Rilis baru: ")) + (update_.name.empty() ? update_.tag : update_.name);
        update_color = kGood;
        break;
      default: update_summary = T("Check for updates in LOGS AND UPDATES", "Periksa update di LOG DAN UPDATE"); break;
    }
    const float cards_top = landscape_
                                ? safe_min_.y + std::max(D(10), ((safe_max_.y - TabBarHeight()) - safe_min_.y - cards_h) / 2)
                                : band.y0 + D(48);
    const float card_x = safe_min_.x + D(16);
    for (int i = 0; i < 3; ++i) {
      const float y0 = cards_top + (card_h + card_gap) * float(i);
      const float yc = y0 + card_h / 2;
      const float x1 = landscape_ ? band.Right(yc) - D(16) : safe_max_.x - D(16);
      if (i == 0) NavCard(T("GAME FILES", "FILE GAME"), game_summary, game_ok_ ? kGood : kBad, kGameFiles, ImVec2(card_x, y0), x1 - card_x, card_h);
      else if (i == 1) NavCard(T("MODS", "MOD"), ModsSummary(), kDim, kMods, ImVec2(card_x, y0), x1 - card_x, card_h);
      else NavCard(T("UPDATES", "UPDATE"), update_summary, update_color, kHelp, ImVec2(card_x, y0), x1 - card_x, card_h);
    }
    // The version: at the band's foot (portrait), the screen's bottom right (landscape) — above the tab bar now.
    const float foot_y = safe_max_.y - TabBarHeight() - ImGui::GetTextLineHeight() - D(8);
    const float left = safe_min_.x + D(26);
    const float vx = landscape_ ? safe_max_.x - ImGui::CalcTextSize(kVersion).x - D(16) : left;
    ImGui::SetCursorScreenPos(ImVec2(vx, foot_y));
    ImGui::TextColored(ImVec4(1, 1, 1, 0.6f), "%s", kVersion);
    {  // Session 81 (Jarrod): across from the version, the same styling
      const char* credit = "Recomp by Jarrodfeng";
      const float cx = landscape_ ? left : safe_max_.x - ImGui::CalcTextSize(credit).x - D(16);
      ImGui::SetCursorScreenPos(ImVec2(cx, foot_y));
      ImGui::TextColored(ImVec4(1, 1, 1, 0.6f), "%s", credit);
    }
  }

  // ---------------------------------------------------------------- a section: the header with the page title, then
  // the page in a scrolling area (touch drags scroll it). The tab bar below does the navigating now: the hamburger
  // and its sidebar are gone (work/launcher-redesign-report.md).
  void SectionPage(ImVec2 size) {
    const float head = D(64);
    // The black band reaches past the title (Jarrod: "TOUCH CONTROLS" / "LOGS AND UPDATES" ran past it); the title
    // shrinks when the screen is too narrow for it.
    theme::Panel band;
    band.x0 = 0, band.y0 = 0, band.h = safe_min_.y + head, band.straight_left = true;
    band.slant = band.h * 0.5f;
    const float title_x = safe_min_.x + D(16);
    float title_px = D(32), title_w = MenuTextSize(title_px, T(kPageNames[page_], kPageNamesId[page_])).x;
    const float room = size.x - title_x - band.slant - D(16);
    if (title_w > room) title_px *= room / title_w, title_w = room;
    band.w = std::clamp(title_x + title_w + D(28) + band.slant, std::min(size.x, D(300)), size.x);
    DrawBackground(size, band, kBandSection);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // The header is the game's black plate with red rules top and bottom, and a red rule on its leaning edge.
    dl->AddLine(ImVec2(0, D(1)), ImVec2(band.w, D(1)), kLineRed, D(2));
    dl->AddLine(ImVec2(0, band.h), ImVec2(band.w - band.slant, band.h), kLineRed, D(2));
    dl->AddLine(ImVec2(band.w, 0), ImVec2(band.w - band.slant, band.h), kLineRed, D(2));

    MenuText(dl, ImVec2(title_x, safe_min_.y + (head - title_px) / 2), title_px, IM_COL32_WHITE,
             T(kPageNames[page_], kPageNamesId[page_]));


    // The page: at most ~760 dp wide, centred (landscape gets wider pages, not a different layout).
    const float pad = D(16), max_w = D(760);
    const float avail = safe_max_.x - safe_min_.x - 2 * pad;
    const float w = std::min(avail, max_w);
    const float x0 = safe_min_.x + pad + (avail - w) / 2;
    // The tab bar sits at the screen's foot, always: the page, its PLAY bar and APPLY & PLAY end above it.
    float bottom_bar = TabBarHeight() + ((page_ == kWm30) ? D(92) : 0);
    const bool apply = page_ != kWm30 && RestartSettingsChanged();  // APPLY & PLAY at the foot (30 YEARS has its own PLAY bar)
    if (apply) bottom_bar += D(84);
    ImGui::SetCursorScreenPos(ImVec2(x0, band.h + D(8)));
    ImGui::BeginChild("##page", ImVec2(w, safe_max_.y - band.h - D(8) - bottom_bar), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar);
    if (scroll_reset_) ImGui::SetScrollY(test_.scroll), scroll_reset_ = false, scroll_.Stop(), notes_scroll_.Stop(), log_scroll_.Stop();  // (a fling does not carry onto the next page)
    TouchScroll();
    switch (page_) {
      case kGameFiles: GameFilesPage(); break;
      case kGraphics: GraphicsPage(); break;
      case kTouch: TouchPage(); break;
      case kDlc: DlcPage(); break;
      case kMods: ModsPage(); break;
      case kWm30: Wm30Page(); break;
      case kSaves: SavesPage(); break;
      case kHelp: HelpPage(); break;
      case kLibrary: LibraryPage(); break;
      default: break;
    }
    ImGui::Dummy(ImVec2(1, D(24)));
    ImGui::EndChild();
    if (page_ == kWm30) Wm30Bar(ImVec2(x0, safe_max_.y - bottom_bar), w);
    if (apply) ApplyPlayBar(ImVec2(x0, safe_max_.y - TabBarHeight() - D(84)), w);
  }

  // The tab bar: HOME / GRAPHICS / CONTROLS / LIBRARY / HELP, always at the screen's foot (Generals-shaped:
  // the five tabs never hide, so every section is one tap away — the hamburger and its sidebar are gone).
  // The open tab wears the game's red parallelogram; the others are dim white on black.
  float TabBarHeight() const { return D(56); }

  void DrawTabBar(ImVec2 size) {
    const float h = TabBarHeight();
    const float y0 = safe_max_.y - h;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0, y0), ImVec2(size.x, size.y), kGameBlack);
    dl->AddLine(ImVec2(0, y0), ImVec2(size.x, y0), kLineRed, D(2));
    static constexpr Page kTabs[] = {kHome, kGraphics, kTouch, kLibrary, kHelp};
    static constexpr const char* kTabNames[] = {"HOME", "GRAPHICS", "CONTROLS", "LIBRARY", "HELP"};
    // v0.6.2: the tab labels in Indonesian (the launcher follows the language).
    static constexpr const char* kTabNamesId[] = {"BERANDA", "GRAFIS", "KONTROL", "PUSTAKA", "BANTUAN"};
    const int n = int(std::size(kTabs));
    const float w = (safe_max_.x - safe_min_.x) / float(n);
    float px = D(20);  // shrink the labels until the widest fits its cell (a narrow portrait phone)
    for (;;) {
      float widest = 0;
      for (int i = 0; i < n; ++i) widest = std::max(widest, MenuTextSize(px, T(kTabNames[i], kTabNamesId[i])).x);
      if (widest <= w - D(12) || px <= D(12)) break;
      px -= 1;
    }
    for (int i = 0; i < n; ++i) {
      const float x0 = safe_min_.x + w * float(i);
      const Page tab = kTabs[i];
      const bool on = tab == kLibrary ? IsLibraryPage(page_) : page_ == tab;
      ImGui::SetCursorScreenPos(ImVec2(x0, y0));
      ImGui::PushID(i);
      const bool pressed = ImGui::InvisibleButton("##tab", ImVec2(w, h));
      ImGui::PopID();
      const bool held = ImGui::IsItemActive();
      if (on || held) {  // the game's selection: the red parallelogram, as on the home rows
        const float sk = (h - D(12)) * 0.22f;
        const ImVec2 bar[4] = {{x0 + D(4) + sk, y0 + D(6)}, {x0 + w - D(4), y0 + D(6)},
                               {x0 + w - D(4) - sk, y0 + h - D(6)}, {x0 + D(4), y0 + h - D(6)}};
        dl->AddConvexPolyFilled(bar, 4, IM_COL32(203, 1, 0, on ? 255 : 120));
      }
      const ImVec2 ts = MenuTextSize(px, T(kTabNames[i], kTabNamesId[i]));
      MenuText(dl, ImVec2(x0 + (w - ts.x) / 2, y0 + (h - ts.y) / 2), px,
               on ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 160), T(kTabNames[i], kTabNamesId[i]));
      if (pressed) GoPage(tab);
    }
  }

  // A Generals-shaped status card: a black plate with a red rule on top, an ALL CAPS title, a one-line summary
  // under it, and the game's red chevron at the right end. A tap opens `page`. The caller places it (Home puts
  // the cards on the band; the LIBRARY hub puts them in the scrolling page).
  bool NavCard(const char* title, const std::string& summary, ImVec4 color, Page page, ImVec2 pos, float w, float h) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::SetCursorScreenPos(pos);
    ImGui::PushID(title);
    const bool pressed = ImGui::InvisibleButton("##card", ImVec2(w, h)) && !drag_cancelled_;
    ImGui::PopID();
    const bool held = ImGui::IsItemActive() && !drag_cancelled_;
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), held ? IM_COL32(60, 8, 11, 255) : IM_COL32(18, 18, 19, 255));
    dl->AddLine(pos, ImVec2(pos.x + w, pos.y), kLineRed, D(2));
    const float px = D(24);
    const ImVec2 ts = MenuTextSize(px, title);
    MenuText(dl, ImVec2(pos.x + D(16), pos.y + D(10)), px, IM_COL32_WHITE, title);
    ImGui::PushClipRect(ImVec2(pos.x + D(16), pos.y), ImVec2(pos.x + w - D(40), pos.y + h), true);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + D(16), pos.y + D(10) + ts.y + D(4)));
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextUnformatted(summary.c_str());
    ImGui::PopStyleColor();
    ImGui::PopClipRect();
    const float cx = pos.x + w - D(30), cy = pos.y + h / 2;
    dl->AddTriangleFilled(ImVec2(cx, cy - D(8)), ImVec2(cx + D(9), cy), ImVec2(cx, cy + D(8)), IM_COL32(255, 255, 255, 200));
    if (pressed) GoPage(page);
    return pressed;
  }

  // The LIBRARY hub's one-line summaries (the same wording the Home cards use, Generals' Home style).
  std::string GameFilesSummary() const {
    return game_ok_ ? std::string(T("Ready: ", "Siap: ")) + GameName() : std::string(T("No game files yet", "Belum ada file game"));
  }

  std::string DlcSummary() {
    if (!dlc_scanned_) ScanDlc();
    return packs_.empty() ? std::string(T("No packs", "Belum ada paket"))
                          : std::to_string(packs_.size()) + (packs_.size() == 1 ? T(" pack", " paket") : T(" packs", " paket"));
  }

  std::string Wm30Summary() {
    if (!game_ok_) return T("Choose your game files first", "Pilih file game kamu dulu");
    EnsureWm30();
    if (!wm30_.ok) return T("The list could not be read", "Daftar tidak bisa dibaca");
    return std::to_string(wm30_.matches.size()) + T(" matches", " match");
  }

  std::string SavesSummary() const {
    if (!save_exists_) return T("No save yet", "Belum ada save");
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%d files, %.1f MB", save_files_, double(save_bytes_) / (1024.0 * 1024.0));
    return buf;
  }

  // The MODS card's one line, in Generals' wording ("No mods" / "N installed"): the songs, superstars and
  // logos in the player's folder, counted once per folder read (ModsReadAgain resets it, like the tron count).
  // A song in both the new-songs folder and the library counts once (the same song by its file name).
  std::string ModsSummary() {
    if (mods_summary_checked_.time_since_epoch().count() == 0) {
      mods_summary_checked_ = std::chrono::steady_clock::now();
      std::error_code ec;
      std::set<std::string> songs;
      for (const fs::path& dir : {music::NewSongsDir(MusicMods()), musiclib::LibraryDir(MusicMods())})
        for (const auto& e : fs::directory_iterator(dir, ec))
          if (e.is_regular_file(ec) && music::IsSongFile(e.path())) songs.insert(U8(e.path().stem()));
      mods_summary_total_ = int(songs.size());
      for (const fs::path& dir : {uf_.root / "mods" / "superstars", LogoOriginalsDir()})
        for (const auto& e : fs::directory_iterator(dir, ec))
          if (e.is_regular_file(ec)) ++mods_summary_total_;
    }
    return mods_summary_total_ == 0 ? std::string(T("No mods yet", "Belum ada mod"))
                                     : std::to_string(mods_summary_total_) + T(" installed", " terpasang");
  }
  std::chrono::steady_clock::time_point mods_summary_checked_{};
  int mods_summary_total_ = 0;

  // 30 YEARS' list, read once from the game files (the page and the LIBRARY card share it).
  void EnsureWm30() {
    if (wm30_.loaded) return;
    wm30_ = wwe2k14::wm30list::Load(files_reader_);
    Wm30Lines();  // S112 LAUNCHOPT: each row's two lines, once
    Log("30 years: %s (%zu matches)", wm30_.ok ? "ok" : wm30_.error.c_str(), wm30_.matches.size());
  }

  // The LIBRARY hub: GAME FILES, DLC, MODS, 30 YEARS and SAVES as cards with a live one-line summary each,
  // so the player sees what is there before opening it (Generals' Home). The content pages are unchanged.
  void LibraryPage() {
    GroupTitle(T("LIBRARY", "PUSTAKA"));
    auto card = [&](const char* title, const std::string& summary, ImVec4 color, Page page) {
      const ImVec2 pos = ImGui::GetCursorScreenPos();
      const float w = ImGui::GetContentRegionAvail().x;
      NavCard(title, summary, color, page, pos, w, D(84));
      ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + D(84) + D(10)));
    };
    card(T("GAME FILES", "FILE GAME"), GameFilesSummary(), game_ok_ ? kGood : kBad, kGameFiles);
    card("DLC", DlcSummary(), kDim, kDlc);
    card(T("MODS", "MOD"), ModsSummary(), kDim, kMods);
    card(T("30 YEARS", "30 TAHUN"), Wm30Summary(), kDim, kWm30);
    card(T("SAVES", "SAVE"), SavesSummary(), kDim, kSaves);
  }

  // Touch: a vertical drag scrolls the page and cancels the press it began on (ImGui has no touch scrolling); S112 SCROLLFEEL: the page
  // flings on after the finger lifts, like an Android list (src\kinetic_scroll_imgui.h FingerScroll; Busy keeps drawing while it moves).
  void TouchScroll() {
    // (true while a drag scrolls the page or the touch caught its fling, the lift frame included: the page's widgets neither tap nor
    // show their pressed look then, S112 LAUNCHOPT review)
    // The page must not claim a drag that started inside a scrollable child (the update-notes box, the log viewer): its hover test
    // leaves child windows out, and it does not start while a child is being dragged — the drag belongs to the window it started in.
    drag_cancelled_ = kinetic::FingerScroll(scroll_, D(1), false,
                                            !slider_active_ && !notes_scroll_.dragging && !log_scroll_.dragging,
                                            /*hover_child_windows=*/false);
    slider_active_ = false;
  }

  // A restart-required setting changed since this launch started (work/ui-inventory.md §9: everything the launcher
  // passes as a start flag and nothing re-reads). The live ones are not in the list: the texture filter and the
  // performance overlay apply at once, dynamic resolution and permanent blood are re-read every frame, menu touch
  // applies when the panel closes. Check for updates is not in the
  // list either: it is the launcher's own, and turning it on checks at once (the toggle calls CheckUpdate itself).
  bool RestartSettingsChanged() const {
    const Settings& a = launch_settings_;
    const Settings& b = s_;
    return a.resolution != b.resolution || a.render_percent != b.render_percent || a.frame_rate != b.frame_rate ||
           a.fps_lock != b.fps_lock || a.aspect != b.aspect || a.language != b.language || a.driver != b.driver ||
           a.shadows != b.shadows || a.depth_of_field != b.depth_of_field || a.film_grain != b.film_grain ||
           a.crowd_density != b.crowd_density || a.sgsr != b.sgsr ||
           a.quality_tier != b.quality_tier ||
           a.dlc != b.dlc || a.dlc_off != b.dlc_off || a.superstars != b.superstars || a.music != b.music ||
           a.touch_mode != b.touch_mode || a.touch_size != b.touch_size || a.touch_opacity != b.touch_opacity ||
           a.touch_vibrate != b.touch_vibrate || a.touch_button_style != b.touch_button_style;
  }

  // The play scene's width: 1280 at 16:9, wider in fill mode (Shape keeps it even, wide_frame.h).
  int RenderPlayWidth() const {
    int sw = 0, sh = 0;
    platform::ScreenSize(sw, sh);
    if (s_.aspect != 1 || sw <= 0 || sh <= 0) return 1280;
    const int w = int(std::lround(1280.0 * (double(std::max(sw, sh)) / double(std::min(sw, sh))) / (16.0 / 9.0)));
    return (w + 1) & ~1;
  }

  // The render-scale slider, next to the RESOLUTION row (work/graphics-slider-spec.md): the fine tune the row's
  // one-tap sizes do not give. 100% = 720 lines; the display is "150% (1920x1080)" — the fill size in fill mode.
  // render_percent 0 follows the resolution row (LOW 67%, MEDIUM 100%, HIGH 150%); dragging it sets the override
  // and the preset row shows CUSTOM (PresetMatch). Restart-required, and the draw scale is in the precompile key,
  // so the next PLAY prepares the shaders once: the note says so.
  void RenderScaleSlider() {
    const int shown =
        s_.render_percent != 0 ? s_.render_percent : RenderPercentFromDrawHeight(EffectiveDrawHeight(s_));
    const int eff_h = EffectiveDrawHeight(s_);  // the slider's override wins over the row (mobile_settings.h)
    const int h = eff_h > 0 ? eff_h : 720;
    const int rw = RenderSizeFromHeight(RenderPlayWidth(), h);
    const int rh = RenderSizeFromHeight(720, h);
    char fmt[64];
    std::snprintf(fmt, sizeof(fmt), "%%d%%%% (%dx%d)", rw, rh);
    int pct = shown;
    if (Slider(T("Render scale", "Skala render"), pct, 50, 400, fmt)) {
      pct = std::clamp((pct + 2) / 5 * 5, 50, 400);  // 5% steps
      if (pct != s_.render_percent) {
        s_.render_percent = pct;
        Save();
        Log("settings: render scale %d%% (%dx%d)", pct, RenderSizeFromHeight(RenderPlayWidth(), RenderDrawHeight(pct)),
            RenderDrawHeight(pct));
      }
    }
    if (s_.render_percent == 0)
      Note(T("Follows the resolution above. Drag to fine-tune it; picking a preset or a resolution follows it again.",
                 "Mengikuti resolusi di atas. Seret untuk menyetelnya; memilih preset atau resolusi akan mengikutinya lagi."));
    else
      Note(T("Applies when the game starts; changing it prepares the shaders once at the next PLAY.",
                 "Berlaku saat game dimulai; mengubahnya menyiapkan shader sekali saat MAIN berikutnya."));
  }

  // The APPLY & PLAY bar at a section page's foot: a black plate with a red rule, the note and the red slant
  // button. The 30 YEARS page keeps its own PLAY THIS MATCH bar instead (it launches with the new settings too).
  void ApplyPlayBar(ImVec2 pos, float w) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float h = D(84);
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), IM_COL32(0, 0, 0, 245));
    dl->AddLine(pos, ImVec2(pos.x + w, pos.y), kLineRed, D(2));
    ImGui::SetCursorScreenPos(ImVec2(pos.x + D(12), pos.y + D(6)));
    ImGui::PushStyleColor(ImGuiCol_Text, kDim);
    ImGui::TextUnformatted(T("Settings changed: they apply when the game starts.", "Pengaturan berubah: berlaku saat game dimulai."));
    ImGui::PopStyleColor();
    if (SlantButton(T("APPLY & PLAY", "TERAPKAN & MAIN"), ImVec2(pos.x + D(12), pos.y + D(32)), ImVec2(w - D(24), D(46)),
                    game_ok_ && !TronZipRunning(), D(28)))
      Play();
  }

  // ---------------------------------------------------------------- widgets (finger-sized, in the game's own voice)
  // A group heading: the game's header treatment — a black plate with red rules top and bottom, white all-caps text
  // in the menu font with the 1 px black drop shadow (MenuText). No rounded corners, no underline accent.
  void GroupTitle(const char* text) {
    ImGui::Dummy(ImVec2(1, D(10)));
    const float px = D(21);
    const std::string upper = UpperAscii(text);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const float h = px + D(12);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(0, 0, 0, 245));
    dl->AddLine(ImVec2(p.x, p.y), ImVec2(p.x + w, p.y), kLineRed, D(2));
    dl->AddLine(ImVec2(p.x, p.y + h), ImVec2(p.x + w, p.y + h), kLineRed, D(2));
    MenuText(dl, ImVec2(p.x + D(12), p.y + D(6)), px, IM_COL32_WHITE, upper.c_str());
    ImGui::Dummy(ImVec2(1, h + D(8)));
  }
  void Note(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, kDim);  // secondary text: white dimmed by alpha, as the game dims
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
  }
  // A full-width row: a square-cornered black bar; the selected one gets the game's red parallelogram at its left
  // end. Returns true when tapped (not when a drag scrolled over it).
  bool Row(const char* id, float h, bool selected, ImVec2* out_min = nullptr) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const bool pressed = ImGui::InvisibleButton(id, ImVec2(w, h)) && !drag_cancelled_;
    const bool held = ImGui::IsItemActive() && !drag_cancelled_;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 bg = held ? IM_COL32(60, 8, 11, 255) : kMenuBlack;
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), bg);
    if (selected) {  // the red parallelogram (smt_menu_red): a slanted red bar at the row's left end
      const float sk = D(6), bw = D(8);
      const ImVec2 q[4] = {{p.x, p.y}, {p.x + bw + sk, p.y}, {p.x + bw, p.y + h}, {p.x, p.y + h}};
      dl->AddConvexPolyFilled(q, 4, kMenuRed);
    }
    if (ImGui::IsItemFocused()) dl->AddRect(p, ImVec2(p.x + w, p.y + h), IM_COL32(255, 255, 255, 160), 0, 0, D(1.5f));
    if (out_min) *out_min = p;
    ImGui::Dummy(ImVec2(0, D(4)) );
    return pressed;
  }
  // Wrapped text height / drawing (the narrow two-column layout wraps labels and notes instead of clipping them).
  float WordMin(const char* text, float scale) const {  // the longest word's width: wrapping never goes below it
    float m = 0;
    std::string t(text), w;
    t += ' ';
    for (char c : t) {
      if (c == ' ') {
        if (!w.empty()) m = std::max(m, ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize() * scale, FLT_MAX, 0, w.c_str()).x);
        w.clear();
      } else w += c;
    }
    return m;
  }
  float WrapH(const char* text, float scale, float wrap) const {
    wrap = std::max(wrap, WordMin(text, scale));
    return ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize() * scale, FLT_MAX, wrap, text).y;
  }
  void WrapText(ImDrawList* dl, ImVec2 at, const char* text, float scale, float wrap, ImU32 col) const {
    wrap = std::max(wrap, WordMin(text, scale));
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * scale, at, col, text, nullptr, wrap);
  }
  // One choice of a list; returns true when picked. `note` is a dim line under the label (wrapped). The selected
  // one carries the game's red right-pointing triangle (next_corsor) at the row's right end — no radio circle.
  bool Choice(const char* label, bool selected, const char* note = nullptr) {
    ImVec2 p;
    const float aw = ImGui::GetContentRegionAvail().x, tw = std::max(D(40), aw - D(14) - D(38));
    const float lh = WrapH(label, 1.f, tw), nh = note ? WrapH(note, 0.82f, tw) : 0;
    const float h = std::max(D(52), lh + (note ? nh + D(3) : 0) + D(20));
    ImGui::PushID(label);
    const bool r = Row("##c", h, selected, &p);
    ImGui::PopID();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float ty = p.y + (h - lh - (note ? nh + D(3) : 0)) / 2;
    WrapText(dl, ImVec2(p.x + D(14), ty), label, 1.f, tw, IM_COL32_WHITE);
    if (note) WrapText(dl, ImVec2(p.x + D(14), ty + lh + D(3)), note, 0.82f, tw, ImGui::GetColorU32(kDim));
    if (selected) {
      const float cx = p.x + aw - D(22), cy = p.y + h / 2, s = D(9);
      dl->AddTriangleFilled(ImVec2(cx - s * 0.6f, cy - s), ImVec2(cx + s * 0.6f, cy), ImVec2(cx - s * 0.6f, cy + s),
                            kMenuRed);
    }
    return r;
  }
  // A switch: a white-outlined square box at the right, with the game's bold angular red checkmark inside when on.
  // No rounded pill, no sliding knob.
  bool Toggle(const char* label, bool& v, const char* note = nullptr) {
    ImVec2 p;
    const float aw = ImGui::GetContentRegionAvail().x, tw = std::max(D(40), aw - D(14) - D(50) - D(6));
    const float lh = WrapH(label, 1.f, tw), nh = note ? WrapH(note, 0.82f, tw) : 0;
    const float h = std::max(note ? D(68) : D(52), lh + (note ? nh + D(3) : 0) + D(20));
    ImGui::PushID(label);
    const bool r = Row("##t", h, false, &p);
    ImGui::PopID();
    if (r) v = !v;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float ty = p.y + (h - lh - (note ? nh + D(3) : 0)) / 2;
    WrapText(dl, ImVec2(p.x + D(14), ty), label, 1.f, tw, IM_COL32_WHITE);
    if (note) WrapText(dl, ImVec2(p.x + D(14), ty + lh + D(3)), note, 0.82f, tw, ImGui::GetColorU32(kDim));
    const float bx = p.x + aw - D(44), by = p.y + h / 2 - D(13), s = D(26);
    dl->AddRect(ImVec2(bx, by), ImVec2(bx + s, by + s), IM_COL32_WHITE, 0, 0, D(1.5f));
    if (v) {  // the game's check_tex: a bold angular red check, two thick strokes
      const ImVec2 a(bx + D(5), by + s * 0.55f), b(bx + s * 0.42f, by + s - D(6)), c(bx + s - D(4), by + D(5));
      dl->AddLine(a, b, kCheckRed, D(4));
      dl->AddLine(b, c, kCheckRed, D(4));
    }
    return r;
  }
  // A drag slider in the game's option_gauge voice: a black track with a white 1 px outline and a gold #F0A100
  // fill up to the gold grab. Square corners throughout.
  bool Slider(const char* label, int& v, int lo, int hi, const char* fmt) {
    ImGui::TextUnformatted(label);
    ImGui::SetNextItemWidth(-1);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(D(10), D(14)));
    ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, D(30));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 0);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(0, 0, 0, 255));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(0, 0, 0, 255));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(0, 0, 0, 255));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, kGold);
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(255, 190, 40, 255));
    // (ImGui writes a slider on its press frame: a touch that stops a fling (drag_cancelled_) must not move it, S112 SCROLLFEEL review)
    int nv = v;
    const bool r = ImGui::SliderInt((std::string("##") + label).c_str(), &nv, lo, hi, fmt) && !drag_cancelled_;
    if (r) v = nv;
    if (ImGui::IsItemActive()) slider_active_ = true;
    const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float frac = hi > lo ? float(std::clamp(v, lo, hi) - lo) / float(hi - lo) : 0.f;
    const float grab = std::max(D(30), (mx.y - mn.y) * 0.5f);
    const float gx = mn.x + grab / 2 + frac * (mx.x - mn.x - grab);  // the grab's centre
    const float fy0 = (mn.y + mx.y) / 2 - D(2.5f), fy1 = (mn.y + mx.y) / 2 + D(2.5f);
    if (gx - grab / 2 > mn.x + D(2)) dl->AddRectFilled(ImVec2(mn.x + D(2), fy0), ImVec2(gx - grab / 2, fy1), kGold);
    dl->AddRect(mn, mx, IM_COL32_WHITE, 0, 0, D(1.5f));
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(4);
    ImGui::Dummy(ImVec2(0, D(4)));
    return r;
  }
  // A full-width button: the slanted red button, flat #CB0100 with a white rim, the label in the menu font.
  bool Button(const char* label, bool enabled = true) {
    const float h = D(54);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    ImGui::BeginDisabled(!enabled);
    // (a touch that caught the page's fling makes the button active for its first frame: no pressed look then, S112 LAUNCHOPT review)
    const bool pressed = ImGui::InvisibleButton(label, ImVec2(w, h)) && !drag_cancelled_;
    ImGui::EndDisabled();
    const bool held = enabled && ImGui::IsItemActive() && !drag_cancelled_;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float sk = h * 0.22f;
    const ImU32 fill = !enabled ? IM_COL32(59, 59, 59, 255) : held ? kHeaderRed : kMenuRed;
    const ImVec2 q[4] = {{p.x + sk, p.y}, {p.x + w, p.y}, {p.x + w - sk, p.y + h}, {p.x, p.y + h}};
    dl->AddConvexPolyFilled(q, 4, fill);
    dl->AddPolyline(q, 4, enabled ? IM_COL32_WHITE : IM_COL32(150, 150, 156, 255), ImDrawFlags_Closed, D(1.5f));
    const std::string text(label, ImGui::FindRenderedTextEnd(label));
    float font_px = D(22);
    ImVec2 ts = MenuTextSize(font_px, text.c_str());
    const float room = w - 2 * sk - D(12);
    if (ts.x > room) font_px *= room / ts.x, ts = MenuTextSize(font_px, text.c_str());
    MenuText(dl, ImVec2(p.x + (w - ts.x) / 2, p.y + (h - ts.y) / 2), font_px,
             enabled ? IM_COL32_WHITE : IM_COL32(170, 170, 176, 255), text.c_str());
    ImGui::Dummy(ImVec2(0, D(2)));
    return pressed;
  }

  // ---------------------------------------------------------------- the pages
  std::string GameName() const {
    if (!s_.game_name.empty() && !game_from_usb_) return s_.game_name;
    return U8(fs::u8path(read_path_).filename());
  }

  void GameFilesPage() {
    GroupTitle(T("YOUR GAME", "GAME KAMU"));
    if (game_ok_) {
      ImGui::TextColored(kGood, T("Ready: %s", "Siap: %s"), GameName().c_str());
      Note(game_from_usb_ ? T("From the USB folder (below).", "Dari folder USB (di bawah).")
                          : T("The file you chose. The app keeps permission to read it.",
                              "File yang kamu pilih. Aplikasi tetap punya izin membacanya."));
      Note(game_is_image_ ? T("Disc image (.iso)", "Disc image (.iso)") : T("Extracted game folder", "Folder game hasil ekstrak"));
    } else {
      ImGui::TextColored(kBad, "%s", game_error_.empty() ? T("No game files yet", "Belum ada file game") : game_error_.c_str());
    }
    ImGui::Dummy(ImVec2(0, D(6)));
    Note(T("Your own WWE 2K14 for Xbox 360, as a disc image (.iso). Nothing from the game comes with this app.",
               "WWE 2K14 milikmu sendiri untuk Xbox 360, sebagai disc image (.iso). Tidak ada bagian game yang disertakan aplikasi ini."));
    ImGui::Dummy(ImVec2(0, D(6)));
    if (Button(T("CHOOSE GAME FILE (.ISO)", "PILIH FILE GAME (.ISO)"))) platform::PickGameFile();
    if (!s_.game_uri.empty() && Button(T("FORGET THE CHOSEN FILE", "LUPAKAN FILE YANG DIPILIH"))) {
      s_.game_uri.clear(), s_.game_name.clear();
      Save();
      RefreshGame();
    }
    GroupTitle(T("OR COPY IT OVER USB", "ATAU SALIN LEWAT USB"));
    Note(T("Connect the phone to a PC and copy the .iso (or the extracted game folder's contents) into:",
           "Hubungkan HP ke PC lalu salin .iso (atau isi folder game hasil ekstrak) ke:"));
    ImGui::TextWrapped("%s", U8(UsbGameDir()).c_str());  // S113 ANDSTORE: the folder in use
    Note(T("A chosen file is used first; without one, the app looks in that folder.",
           "File yang dipilih dipakai dulu; kalau tidak ada, aplikasi mencari di folder itu."));
    if (Button(T("LOOK AGAIN", "LIHAT LAGI"))) RefreshGame();
  }

  // Session 72 (Android drivers): the chosen driver must still be in the app (an update can drop one), and a trial
  // file left from the last PLAY means the game never got going with it: back to the phone's own driver.
  fs::path DriverTrialPath() const { return files_ / "driver_trial"; }
  // Session 73: the custom driver of the last PLAY, until the player has said whether it looked right.
  fs::path DriverAskPath() const { return files_ / "driver_ask"; }
  std::string driver_ask_;  // asked on GRAPHICS: the game got going with it last time
  bool DriverBundled(const std::string& file) const {
    const fs::path dir = platform::NativeLibDir();
    std::error_code ec;
    return !dir.empty() && fs::is_regular_file(dir / file, ec);
  }
  std::string DriverName(const std::string& id) const {
    for (const auto& d : kDrivers)
      if (id == d.file) return d.name;
    if (const UserDriver* u = FindUserDriver(id)) return u->name;
    return "the custom driver";
  }

  // Part 8 (a player: "upload their own drivers from their storage"): the drivers the player imported, one folder each
  // under platform::DriversDir() with the wwe2k14_driver.json DriverImport.java writes.
  struct UserDriver {
    std::string folder, name, library, description, version, author;
  };
  void ScanDrivers() {
    user_drivers_.clear();
    std::error_code ec;
    const fs::path root = platform::DriversDir();
    if (root.empty()) return;
    for (const auto& e : fs::directory_iterator(root, ec)) {
      const std::string folder = U8(e.path().filename());
      if (!e.is_directory(ec) || folder.empty() || folder[0] == '.') continue;
      UserDriver d;
      d.folder = folder;
      try {
        std::ifstream f(e.path() / "wwe2k14_driver.json", std::ios::binary);
        if (!f) continue;
        const nlohmann::json j = nlohmann::json::parse(f);
        Get(j, "name", d.name), Get(j, "library", d.library), Get(j, "description", d.description);
        Get(j, "version", d.version), Get(j, "author", d.author);
      } catch (...) {
        continue;
      }
      if (d.library.empty() || !fs::is_regular_file(e.path() / fs::u8path(d.library), ec)) continue;
      if (d.name.empty()) d.name = d.folder;
      user_drivers_.push_back(std::move(d));
    }
    std::sort(user_drivers_.begin(), user_drivers_.end(),
              [](const UserDriver& a, const UserDriver& b) { return a.folder < b.folder; });
  }
  const UserDriver* FindUserDriver(const std::string& id) const {
    if (id.rfind(kUserDriverPrefix, 0) != 0) return nullptr;
    const std::string folder = id.substr(std::string(kUserDriverPrefix).size());
    for (const auto& d : user_drivers_)
      if (d.folder == folder) return &d;
    return nullptr;
  }
  void RemoveUserDriver(const UserDriver& d) {
    const std::string name = d.name, id = kUserDriverPrefix + d.folder;
    std::error_code ec;
    fs::remove_all(platform::DriversDir() / fs::u8path(d.folder), ec);
    Log("driver: removed %s (%s)%s", d.folder.c_str(), name.c_str(), ec ? (" - " + ec.message()).c_str() : "");
    if (s_.driver == id) s_.driver.clear(), Save();
    ScanDrivers();
    ShowToast(ec ? std::string(T("Could not remove ", "Tidak bisa menghapus ")) + name
                  : std::string(T("Removed ", "Dihapus ")) + name);
  }
  void CheckDriver() {
    std::error_code ec;
    const bool trial_left = fs::exists(DriverTrialPath(), ec);
    if (fs::exists(DriverAskPath(), ec)) {
      std::string id;
      std::getline(std::ifstream(DriverAskPath()), id);
      fs::remove(DriverAskPath(), ec);
      if (!trial_left && id == s_.driver && !IdListHas(s_.drivers_ok, id) && !IdListHas(s_.drivers_bad, id)) {
        driver_ask_ = id;
        Log("driver: asking whether %s looked right", id.c_str());
      }
    }
    if (trial_left) {
      // The trial file names the driver it was written for (Play). Only that driver is given up: a
      // marker naming another driver is stale (left in an old folder, or the choice changed since),
      // and clearing the current choice over it would drop the player to the phone's driver silently.
      std::string trial_id;
      std::getline(std::ifstream(DriverTrialPath()), trial_id);
      if (!trial_id.empty() && trial_id.back() == '\r') trial_id.pop_back();
      fs::remove(DriverTrialPath(), ec);
      if (!s_.driver.empty() && trial_id == s_.driver) {
        Log("driver: %s did not get the game running last time: back to the phone's driver", s_.driver.c_str());
        ShowToast(std::string(DriverName(s_.driver)) +
                    T(" did not start the game: back to your phone's own driver",
                      " tidak memulai game: kembali ke driver bawaan HP"));
        s_.driver.clear();
        Save();
      } else {
        Log("driver: stale trial marker for %s ignored: the chosen driver stays %s",
            trial_id.empty() ? "(unnamed)" : trial_id.c_str(),
            s_.driver.empty() ? "(the phone's own)" : s_.driver.c_str());
      }
    }
    const bool user = s_.driver.rfind(kUserDriverPrefix, 0) == 0;
    if (!s_.driver.empty() && (user ? !FindUserDriver(s_.driver) : !DriverBundled(s_.driver))) {
      Log("driver: %s is not in this app: the phone's driver", s_.driver.c_str());
      ShowToast(std::string(DriverName(s_.driver)) +
                T(" is not in this app any more: back to your phone's own driver. Pick a driver again under GRAPHICS.",
                  " tidak ada lagi di aplikasi ini: kembali ke driver bawaan HP. Pilih driver lagi di GRAFIS."));
      s_.driver.clear();
      Save();
    }
  }

  // v0.6.0 (driver packs): this phone's GPU, from CHECK THIS PHONE's "GPU: <name>, Vulkan ..." line (RunCheck
  // runs it first when the launcher has not checked yet).
  std::string GpuName() {
    if (gpu_name_.empty()) {
      if (check_.empty()) RunCheck();
      for (const auto& line : check_) {
        if (line.text.rfind("GPU: ", 0) == 0) {
          const size_t end = line.text.find(", Vulkan ", 5);
          gpu_name_ = line.text.substr(5, end == std::string::npos ? std::string::npos : end - 5);
          break;
        }
      }
    }
    return gpu_name_;
  }

  // v0.6.0: ask GitHub for the driver packs of this phone's GPU, one fetch per repo.
  void FetchDriverFeed() {
    const std::string gpu = GpuName();
    const driver_feed::GpuFamily family = driver_feed::DetectFamily(gpu);
    feed_sources_ = driver_feed::SourcesFor(family, driver_feed::AdrenoModel(gpu), driver_feed::MaliModel(gpu));
    feed_offers_.clear();
    feed_pending_ = 0;
    feed_checked_ = true;
    std::vector<std::string> repos;
    for (const auto& s : feed_sources_)
      if (std::find(repos.begin(), repos.end(), std::string(s.repo)) == repos.end()) repos.push_back(s.repo);
    feed_pending_ = int(repos.size());
    for (const auto& repo : repos) platform::FetchDriverFeed(driver_feed::FeedUrl(repo));
    Log("driver feed: checking %d %s for %s (%s)", feed_pending_, feed_pending_ == 1 ? "repo" : "repos",
        gpu.empty() ? "an unknown GPU" : gpu.c_str(), driver_feed::FamilyName(family));
  }

  void GraphicsPage() {
    if (!driver_ask_.empty()) {  // Session 73 (idea 10)
      GroupTitle(T("YOUR LAST GAME", "GAME TERAKHIR KAMU"));
      Note((std::string(T("Did the game look right with ", "Apakah gamenya terlihat benar dengan ")) + DriverName(driver_ask_) +
            T("? White or missing textures, wrong colours or broken models mean this driver draws wrongly on this phone.",
              "? Tekstur putih atau hilang, warna salah, atau model rusak berarti driver ini menggambar dengan salah di HP ini."))
               .c_str());
      if (Button(T("YES, IT LOOKED RIGHT", "YA, TERLIHAT BENAR"))) {
        IdListAdd(s_.drivers_ok, driver_ask_);
        Log("driver: %s looked right (the player)", driver_ask_.c_str());
        driver_ask_.clear();
        Save();
      }
      if (Button(T("NO, IT LOOKED BROKEN", "TIDAK, TERLIHAT RUSAK"))) {
        IdListAdd(s_.drivers_bad, driver_ask_);
        Log("driver: %s looked broken (the player): back to the phone's driver", driver_ask_.c_str());
        ShowToast(DriverName(driver_ask_) +
                      T(" is marked as drawing wrongly here: back to your phone's own driver",
                        " ditandai menggambar dengan salah di sini: kembali ke driver bawaan HP"),
                    8000);
        if (s_.driver == driver_ask_) s_.driver.clear();
        driver_ask_.clear();
        Save();
      }
    }
    // Session 94 (Jarrod's redesign): two columns in both orientations, no subheading text under the options. The groups
    // come in ROWS of pairs that start at the same height (a table row each, as tall as the taller block); every block
    // sits on its own lighter panel with a clear gutter of page background between the two columns.
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(D(8), 0));
    int pair_id = 0;
    // One pair: draw(left) then draw(right); `first` / `second` are lambdas filling their cell.
    auto Pair = [&](auto&& left, auto&& right) {
      ImGui::PushID(pair_id++);
      const ImVec2 top = ImGui::GetCursorScreenPos();
      const float full_w = ImGui::GetContentRegionAvail().x;
      if (ImGui::BeginTable("##pair", 3, ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_PadOuterX)) {
        ImGui::TableSetupColumn("l", ImGuiTableColumnFlags_WidthStretch, 1.f);
        ImGui::TableSetupColumn("g", ImGuiTableColumnFlags_WidthFixed, D(8));
        ImGui::TableSetupColumn("r", ImGuiTableColumnFlags_WidthStretch, 1.f);
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        left();
        ImGui::Dummy(ImVec2(1, D(8)));
        ImGui::TableSetColumnIndex(1);
        ImGui::TableSetColumnIndex(2);
        right();
        ImGui::Dummy(ImVec2(1, D(8)));
        ImGui::EndTable();
      }
      ImGui::PopID();
      {  // a 2 px divider centred in the gutter, fading out over the top and bottom 15% of the pair's height
        const float y0 = top.y, y1 = ImGui::GetCursorScreenPos().y, fade = (y1 - y0) * 0.15f;
        const float cx = top.x + full_w / 2, hw = D(1);
        const ImU32 solid = IM_COL32(123, 12, 16, 255), clear = IM_COL32(123, 12, 16, 0);  // #7B0C10, the game's dark-red divider
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilledMultiColor(ImVec2(cx - hw, y0), ImVec2(cx + hw, y0 + fade), clear, clear, solid, solid);
        dl->AddRectFilled(ImVec2(cx - hw, y0 + fade), ImVec2(cx + hw, y1 - fade), solid);
        dl->AddRectFilledMultiColor(ImVec2(cx - hw, y1 - fade), ImVec2(cx + hw, y1), solid, solid, clear, clear);
      }
      ImGui::Dummy(ImVec2(1, D(12)));
    };
    Pair(
        [&] {
          GroupTitle(T("PRESET", "PRESET"));  // five presets, weakest first: RATA TANAH / LOW / MEDIUM / HIGH / RATA KANAN
          const int preset_match = PresetMatch(s_);
          if (Choice(T("AUTO  (default)", "OTOMATIS  (bawaan)"), s_.quality_tier == 0)) LeaveLow(0);
          for (int i = 0; i < kPresetCount; ++i) {
            const Preset& p = kPresets[i];
            if (Choice(T(p.name, p.name_id), s_.quality_tier != 0 && preset_match == i, T(p.note, p.note_id))) {
              if (i <= 1) {  // RATA TANAH and LOW: the crowd they move is given back on the way out if untouched (as before)
                if (s_.quality_tier != 1) low_prev_crowd_ = s_.crowd_density;
                ApplyPreset(s_, 0);  // (also clears the render-scale override: the slider follows the preset again)
                s_.quality_tier = 1;
              } else {
                low_prev_crowd_ = -1;  // the preset's crowd wins; nothing to give back
                ApplyPreset(s_, i);  // (also clears the render-scale override: the slider follows the preset again)
                s_.quality_tier = 2;
              }
              Save();
              Log("settings: preset %s applied", p.name);
            }
          }
          if (preset_match < 0 && s_.quality_tier != 0)
            Note(T("CUSTOM: your settings don't match a preset. Pick one to apply it.",
                 "KUSTOM: pengaturanmu tidak cocok dengan preset mana pun. Pilih satu untuk menerapkannya."));
        },
        [&] {
          GroupTitle(T("RESOLUTION", "RESOLUSI"));
          for (int i = 0; i < kResolutionCount; ++i) {
            const std::string label = std::string(kResolutions[i].name) + (i == kDefaultResolution ? T("  (default)", "  (bawaan)") : "") +
                                      (kResolutions[i].resolution == 1 ? T("  (heavy)", "  (berat)") : "");
            if (Choice(label.c_str(), s_.resolution == i)) s_.resolution = i, s_.render_percent = 0, Save();
          }
          RenderScaleSlider();  // v0.6.0: the fine tune next to the row (the row is the one-tap size)
        });
    Pair(
        [&] {
          GroupTitle(T("FRAME RATE", "FRAME RATE"));
          for (const auto& f : kFrameRates)
            if (Choice(T(f.name, f.name_id), s_.frame_rate == f.value, T(f.note, f.note_id))) s_.frame_rate = f.value, Save();
          GroupTitle(T("FPS LOCK", "KUNCI FPS"));  // v0.6.0: the cap that holds the rate steady
          // RATA TANAH and LOW offer 30 and 60 only (30 is the lowest); the other
          // presets and tweaked settings offer all four. Both weakest presets' own lock is
          // 30, so the current choice is never one of the hidden ones.
          const int lock_preset = PresetMatch(s_);
          for (const auto& l : kFpsLocks)
            if (FpsLockShown(lock_preset, l.value) &&
                Choice(T(l.name, l.name_id), s_.fps_lock == l.value, T(l.note, l.note_id)))
              s_.fps_lock = l.value, Save();
          if (lock_preset == 0 || lock_preset == 1)
            Note(T("The weakest presets offer 30 and 60 only: 30 is the steadiest on a weak phone.",
                 "Preset paling lemah hanya menyediakan 30 dan 60: 30 paling stabil di HP yang lemah."));
          Note(T("Caps the frame rate so it holds steady instead of swinging. While set, it wins over FRAME RATE's step rate; the entrance look still follows FRAME RATE. Takes effect when the game starts.",
               "Membatasi frame rate supaya stabil, tidak naik-turun. Saat dipasang, ia mengalahkan step rate FRAME RATE; tampilan entrance tetap mengikuti FRAME RATE. Berlaku saat game dimulai."));
        },
        [&] {
          GroupTitle(T("UPSCALING", "UPSCALING"));
          if (Toggle(T("SGSR Upscaling", "SGSR Upscaling"), s_.sgsr)) Save();
          // Dynamic resolution (src\dynamic_res.h): a step smaller while the phone cannot keep up, back up
          // when it can. Read once at start, so it is restart-required like the other rows here.
          if (Toggle(T("Dynamic Resolution", "Resolusi Dinamis"), s_.dynamic_res,
                     T("Lowers the resolution a step while the phone cannot keep up, then steps back up when it can. Takes effect when the game starts.",
                       "Menurunkan resolusi selangkah saat HP tidak sanggup, lalu naik lagi saat sudah bisa. Berlaku saat game dimulai.")))
            Save();
          // Session 112: the battery-temperature limit (src\dynamic_res.h): one step down at or above it,
          // back up once the battery cools 2 C below it. Only with Dynamic Resolution on; restart-required
          // like the other rows here.
          if (Slider(T("Battery temperature limit", "Batas suhu baterai"), s_.battery_temp_limit_c, 35, 50, "%d C")) {
            s_.battery_temp_limit_c = std::clamp(s_.battery_temp_limit_c, 35, 50);
            Save();
          }
          Note(T("Steps the resolution down one step when the battery reaches this temperature; it steps back up once the battery cools 2 degrees below it. Only with Dynamic Resolution on. Takes effect when the game starts.",
                 "Menurunkan resolusi selangkah saat baterai mencapai suhu ini; naik lagi setelah baterai dingin 2 derajat di bawahnya. Hanya bila Resolusi Dinamis menyala. Berlaku saat game dimulai."));
        });
    Pair(
        [&] {
          GroupTitle(T("SCREEN SHAPE", "BENTUK LAYAR"));
          if (Choice("16:9", s_.aspect == 0)) s_.aspect = 0, Save();
          if (Choice(T("FILL THE SCREEN", "ISI LAYAR"), s_.aspect == 1,
                     T("Widens the view without stretching it. Still new: watch the far edges for anything popping in and out. Menus stay 16:9.",
                       "Melebarkan tampilan tanpa meregangkannya. Masih baru: perhatikan pinggir layar, mungkin ada yang muncul-hilang. Menu tetap 16:9.")))
            s_.aspect = 1, Save();
        },
        [&] {
          // Session 85: the PC launcher's SHADOWS, DEPTH OF FIELD and CROWD DENSITY (Jarrod's order).
          GroupTitle(T("EFFECTS", "EFEK"));
          if (Toggle(T("Shadows", "Bayangan"), s_.shadows)) Save();
          if (Toggle(T("Depth of field", "Depth of field"), s_.depth_of_field)) Save();
          if (Toggle(T("Vintage look (retro arenas)", "Tampilan vintage (arena retro)"), s_.film_grain)) Save();  // S100 parity S3; S103 VTG2: sepia + darkening + grain + dark edges, one switch
          if (Slider(T("Crowd density", "Kepadatan penonton"), s_.crowd_density, 0, 100, "%d%%")) {
            s_.crowd_density = (std::clamp(s_.crowd_density, 0, 100) + 5) / 10 * 10;
            Save();
          }
          Note(T("100% is the normal look; 0% is an empty arena. Takes effect when the game starts.",
                 "100% tampilan normal; 0% arena kosong. Berlaku saat game dimulai."));
        });
    Pair(
        [&] {
          GroupTitle(T("LANGUAGE", "BAHASA"));
          for (const auto& l : kLanguages)
            if (Choice(T(l.name, l.name_id), s_.language == l.id)) {
              // The launcher switches at once: the language row only changes s_.language and saves it,
              // and T() reads it on the next frame. The lines that are stored, not drawn (the Indonesian
              // note, the last run, the phone check), are refreshed here so they follow too.
              s_.language = l.id, Save();
              RefreshIndonesianNote();
              if (!last_run_.empty()) last_run_ = check::LastRun(logs_, -1, true);
              if (!check_.empty()) RunCheck();
            }
          if (s_.language == indonesian::kLanguageId && !indonesian_note_.empty()) Note(indonesian_note_.c_str());
        },
        [&] {
          // Session 90 (Jarrod): the PC launcher's Advanced TRUE NATIVE, on the phone too. S101 (Jarrod, 2026-11-13: "yes hide true
          // native"): hidden; owner mode draws everything, the setting stays on (mobile_settings.h forces it on load).
          GroupTitle(T("TEXTURE FILTERING", "FILTER TEKSTUR"));
          static constexpr const char* kFilters[] = {"STANDARD", "8X", "16X"};
          static constexpr const char* kFiltersId[] = {"STANDAR", "8X", "16X"};
          ImGui::PushID("tf");
          for (int i = 0; i < 3; ++i)
            if (Choice(T(kFilters[i], kFiltersId[i]), s_.texture_filter == i)) s_.texture_filter = i, Save();
          ImGui::PopID();
          Note(T("The one setting that applies at once, even while playing. Everything else on this page applies when the game starts.",
               "Satu-satunya pengaturan yang langsung berlaku, bahkan saat bermain. Semua yang lain di halaman ini berlaku saat game dimulai."));
        });
    ImGui::PopStyleVar();
    GroupTitle(T("GRAPHICS DRIVER", "DRIVER GRAFIS"));
    // Generals' driver picker: the phone's GPU sits next to the choice, as the info the choice is made on.
    Note((std::string(T("Your GPU: ", "GPU kamu: ")) + (GpuName().empty() ? std::string(T("not read yet", "belum dibaca")) : GpuName()) + ".").c_str());
    // S172: the weak Mali class keeps its crowd on the CPU with any driver
    // (crowd_gpu_guard.h); say so where the driver is picked, so MaliSX2
    // below is not read as the crowd fix it did not prove to be.
    if (wwe2k14::crowd_guard::IsWeakMali(GpuName())) Note(wwe2k14::crowd_guard::WeakMaliNote(Ind()));
    if (Choice(T("YOUR PHONE'S OWN DRIVER  (default)", "DRIVER BAWAAN HP  (bawaan)"), s_.driver.empty())) s_.driver.clear(), Save();
    for (size_t i = 0; i < std::size(kDrivers); ++i) {
      const auto& d = kDrivers[i];
      if (i >= driver_bundled_.size() || !driver_bundled_[i]) continue;
      if (Choice(d.name, s_.driver == d.file)) s_.driver = d.file, Save();
      Note(T(d.note, d.note_id));
      if (IdListHas(s_.drivers_bad, d.file)) Note(T("You said it drew wrongly on this phone.", "Kamu bilang driver ini menggambar dengan salah di HP ini."));
    }
    // Part 8: the player's own drivers.
    const UserDriver* remove = nullptr;
    for (const auto& d : user_drivers_) {
      const std::string id = kUserDriverPrefix + d.folder;
      ImGui::PushID(d.folder.c_str());
      if (Choice((d.name + T("  (yours)", "  (milikmu)")).c_str(), s_.driver == id)) s_.driver = id, Save();
      std::string about = d.description;
      if (!d.version.empty()) about += (about.empty() ? "" : " ") + std::string("(") + d.version + ")";
      if (!d.author.empty()) about += (about.empty() ? (Ind() ? "Oleh " : "By ") : (Ind() ? ". Oleh " : ". By ")) + d.author;
      Note(((about.empty() ? std::string() : about + ". ") +
            T("You added this one; it is not tested by the project.", "Kamu yang menambahkan ini; belum diuji oleh proyek ini."))
               .c_str());
      if (s_.driver == id && Button(T("REMOVE THIS DRIVER", "HAPUS DRIVER INI"))) remove = &d;
      ImGui::PopID();
    }
    if (remove) RemoveUserDriver(*remove);
    // v0.6.0 (driver packs): offered packs for this phone's GPU, fetched from the driver projects' GitHub
    // releases (ARMSX2's list and the other public packs — Turnip, MaliSX2, MdiEx/RADV Xclipse, Qualcomm).
    // PanVK was in that list until v0.6.5 and is out of the feed now (it drew a garbled picture on Mali-G68).
    // A pack downloads and imports through DriverImport, like a picked file, into getFilesDir()/drivers/; the
    // phone's own driver stays the default and a pack is opt-in, with the trial and the fallback watching it.
    GroupTitle(T("MORE DRIVERS", "DRIVER LAINNYA"));
    {
      const std::string gpu = GpuName();
      const driver_feed::GpuFamily family = driver_feed::DetectFamily(gpu);
      const int adreno_model = driver_feed::AdrenoModel(gpu);
      const int mali_model = driver_feed::MaliModel(gpu);
      Note(driver_feed::FamilyNote(family, adreno_model, mali_model, Ind()).c_str());
      const std::vector<driver_feed::FeedSource> sources =
          driver_feed::SourcesFor(family, adreno_model, mali_model);
      if (!sources.empty()) {
        if (!feed_checked_) {
          if (Button(T("CHECK FOR DRIVERS", "PERIKSA DRIVER"))) FetchDriverFeed();
        } else if (feed_pending_ > 0) {
          Note(T("Checking GitHub for the newest packs...", "Memeriksa GitHub untuk paket terbaru..."));
        } else if (feed_offers_.empty()) {
          Note(T("GitHub had no pack for this GPU just now.", "GitHub tidak punya paket untuk GPU ini sekarang."));
          if (Button(T("CHECK AGAIN", "PERIKSA LAGI"))) FetchDriverFeed();
        } else {
          if (!feed_downloading_.empty()) Note((std::string(T("Downloading ", "Mengunduh ")) + feed_downloading_ + "...").c_str());
          for (const auto& o : feed_offers_) {
            ImGui::PushID(o.url.c_str());
            Note((o.name + " " + o.version + " (" + o.repo + ")" + (o.recommended ? T(" - recommended", " - direkomendasikan") : "") + ". " +
                  (Ind() ? o.note_id : o.note))
                     .c_str());
            if (feed_downloading_.empty() && Button((std::string(T("GET ", "AMBIL ")) + o.name + " " + o.version).c_str())) {
              feed_downloading_ = o.asset;
              platform::DownloadDriver(o.url, o.sha256);
            }
            ImGui::PopID();
          }
          if (feed_downloading_.empty() && Button(T("CHECK AGAIN", "PERIKSA LAGI"))) FetchDriverFeed();
        }
        Note(T("After it downloads, the pack is added above and chosen. Try another driver if the picture is wrong "
               "or slow — one that does not suit your phone is skipped, and a game that does not start with it "
               "goes back to your phone's own driver next time.",
               "Setelah terunduh, paket ditambahkan di atas dan dipilih. Coba driver lain kalau gambarnya salah "
               "atau lambat — driver yang tidak cocok dengan HP kamu dilewati, dan game yang tidak bisa dimulai "
               "dengan driver itu kembali ke driver bawaan HP lain kali."));
      }
    }
    if (Button(T("ADD YOUR OWN DRIVER (.ZIP OR .SO)", "TAMBAH DRIVER SENDIRI (.ZIP ATAU .SO)"))) platform::ImportDriver(platform::DriversDir());
    Note(T("A driver package as Android emulators' driver managers use them (a .zip with the driver and its meta.json), "
           "or the driver's .so on its own, for 64-bit ARM. It is copied into the app.",
           "Paket driver seperti yang dipakai manajer driver emulator Android (file .zip berisi driver dan meta.json-nya), "
           "atau file .so driver itu sendiri, untuk ARM 64-bit. Paket disalin ke dalam aplikasi."));
    Note(T("Try another driver if the picture is wrong or slow. One that does not suit your phone is skipped "
           "(the game uses your phone's own driver), and if the game does not start with it, the launcher goes back "
           "to your phone's own driver.",
           "Coba driver lain kalau gambarnya salah atau lambat. Driver yang tidak cocok dengan HP kamu dilewati "
           "(game memakai driver bawaan HP), dan kalau game tidak bisa dimulai dengan driver itu, launcher kembali "
           "ke driver bawaan HP."));
  }

  // S112 SCROLLFEEL review: the page draws at the panel's rate while it scrolls, so the moved-controls file is looked at when its answer
  // can change, not every frame: the page opening, the launcher coming back to the front (TouchEditActivity or a game's editor wrote
  // it), our own remove.
  fs::path TouchLayoutPath() const { return files_ / "touch_layout.txt"; }
  void ReadTouchLayout() {
    std::error_code ec;
    touch_layout_saved_ = fs::exists(TouchLayoutPath(), ec);
  }
  bool touch_layout_saved_ = false;
  void TouchPage() {
    GroupTitle(T("SHOW TOUCH CONTROLS", "TAMPILKAN KONTROL SENTUH"));
    static constexpr const char* kModes[] = {"AUTOMATIC (hidden with a controller)", "ALWAYS", "OFF"};
    static constexpr const char* kModesId[] = {"OTOMATIS (tersembunyi saat ada controller)", "SELALU", "MATI"};
    for (int i = 0; i < 3; ++i)
      if (Choice(T(kModes[i], kModesId[i]), s_.touch_mode == i)) s_.touch_mode = i, Save();
    GroupTitle(T("LOOK AND FEEL", "TAMPILAN DAN NUANSA"));
    if (Slider(T("Size", "Ukuran"), s_.touch_size, 60, 150, "%d%%")) Save();
    if (Slider(T("Opacity", "Opasitas"), s_.touch_opacity, 20, 100, "%d%%")) Save();
    if (Toggle(T("Vibrate on press", "Getar saat ditekan"), s_.touch_vibrate, T("A short buzz for each button", "Getaran singkat untuk tiap tombol"))) Save();
    // S141 (button style): the buttons' look only - Xbox letters or PlayStation shapes, the way PES does it (one
    // layout, only the look changes). The game buttons stay the same.
    GroupTitle(T("BUTTON STYLE", "GAYA TOMBOL"));
    static constexpr const char* kButtonStyles[] = {"XBOX", "PLAYSTATION"};
    for (int i = 0; i < 2; ++i)
      if (Choice(kButtonStyles[i], s_.touch_button_style == i)) s_.touch_button_style = i, Save();
    Note(T("PlayStation shows shapes (cross, circle, square, triangle) and L1 / L2 / R1 / R2; the game buttons stay the same.",
           "PlayStation menampilkan bentuk (silang, lingkaran, kotak, segitiga) dan L1 / L2 / R1 / R2; tombol di game tetap sama."));
    // S114 PADVIS: the menu touch (default on, as the PC mouse); the game reads --wwe2k14_menu_touch (src\touch_padvis.h).
    GroupTitle(T("MENUS", "MENU"));
    if (Toggle(T("MENU TOUCH", "SENTUH MENU"), s_.menu_touch,
               T("Tap a menu item to pick it, tap it again to go in. The touch controls hide on the menus; the small controller icon in "
                 "the corner brings them back. Off: the touch controls show on the menus too",
                 "Ketuk item menu untuk memilihnya, ketuk lagi untuk masuk. Kontrol sentuh bersembunyi di menu; ikon controller kecil di "
                 "pojok membawanya kembali. Mati: kontrol sentuh tampil di menu juga")))
      Save();
    // Session 74 (players asked for it): drag the controls to new places (TouchEditActivity saves the file; in a game,
    // Back -> MOVE TOUCH CONTROLS does the same). S146: the editor is the PES-style one (TouchPad): tap a control for
    // its panel (size, opacity, shown, sticky, snap), pinch to resize, reset this / reset all at the top right.
    GroupTitle(T("POSITIONS", "POSISI"));
    if (Button(T("MOVE THE CONTROLS", "PINDAHKAN KONTROL"))) platform::EditTouchLayout(s_.touch_size, s_.touch_opacity, s_.touch_button_style);
    if (touch_layout_saved_ && Button(T("PUT THE CONTROLS BACK", "KEMBALIKAN KONTROL"))) {
      std::error_code ec;
      fs::remove(TouchLayoutPath(), ec);
      ReadTouchLayout();
    }
    Note(T("Touch a control to select it, then set its size and opacity and whether it is shown, sticky or snapping "
           "in the panel below. Drag to move it, pinch to resize it. Then DONE. In a game, Back opens the same editor "
           "(MOVE TOUCH CONTROLS).",
           "Sentuh sebuah kontrol untuk memilihnya, lalu atur ukuran dan opasitasnya serta apakah ia ditampilkan, "
           "tetap tertekan, atau snap di panel bawah. Seret untuk memindahkannya, cubit untuk mengubah ukurannya. "
           "Lalu SELESAI. Di dalam game, Back membuka editor yang sama (MOVE TOUCH CONTROLS)."));
    Note(T("A layout drawn over the game: sticks, d-pad, face buttons, bumpers, triggers, stick clicks, and Start / "
           "View at the top centre. BUTTON STYLE above picks Xbox letters or PlayStation shapes. A connected controller hides it (automatic).",
           "Layout yang digambar di atas game: stick, d-pad, tombol muka, bumper, trigger, klik stick, dan Start / "
           "View di tengah atas. GAYA TOMBOL di atas memilih huruf Xbox atau bentuk PlayStation. Controller yang terhubung menyembunyikannya (otomatis)."));
  }

  void ScanDlc() {
    dlc_scanned_ = true;
    packs_ = wwe2k14::dlc::Scan(DlcDir());
    pack_names_.clear();
    std::map<int, std::string> names;
    for (const auto& p : packs_) {
      if (p.status != wwe2k14::dlc::Status::kReady || p.string_pack.empty()) continue;
      try {
        for (const auto& [id, n] : wwe2k14::dlc::NamesFromPack(p)) names.emplace(id, n);
      } catch (...) {
      }
    }
    for (const auto& p : packs_) {
      std::string list;
      for (int id : p.char_ids) {
        const auto n = names.find(60000 + id);
        const std::string name = n != names.end() && !n->second.empty() ? wwe2k14::dlc::ReadableName(n->second)
                                                                        : "#" + std::to_string(id);
        list += (list.empty() ? "" : ", ") + name;
      }
      pack_names_.push_back(list);
    }
    Log("dlc: %zu packs in %s", packs_.size(), U8(DlcDir()).c_str());
  }

  void DlcPage() {
    GroupTitle(T("DOWNLOADABLE CONTENT", "KONTEN UNDUHAN"));
    if (Toggle(T("Use DLC", "Pakai DLC"), s_.dlc, T("Packs below load with the game", "Paket di bawah dimuat bersama game"))) Save();
    if (Button(T("ADD DLC FILES", "TAMBAH FILE DLC"), !FolderChanging())) platform::AddDlc(DlcDir());  // (S113 ANDSTORE review: not into a folder that is moving)
    Note((std::string(T("Pick the packs as they sit on the console's drive (copied with FATXplorer, for example). They are copied into ",
                       "Pilih paket seperti apa adanya di drive konsol (disalin dengan FATXplorer, misalnya). Paket disalin ke ")) +
          U8(DlcDir()) + T("; over USB, put them there yourself.", "; lewat USB, taruh sendiri di sana.")).c_str());
    if (Button(T("LOOK AGAIN", "LIHAT LAGI"))) ScanDlc();
    GroupTitle(T("PACKS", "PAKET"));
    if (packs_.empty()) Note(T("No packs yet.", "Belum ada paket."));
    std::vector<int> off = ParseIds(s_.dlc_off);
    for (size_t i = 0; i < packs_.size(); ++i) {
      const auto& p = packs_[i];
      const bool ready = p.status == wwe2k14::dlc::Status::kReady;
      bool on = ready && std::find(off.begin(), off.end(), p.pack_id) == off.end();
      const std::string title = (p.package && !p.package_name.empty() ? p.package_name : p.folder) +
                                (p.pack_id >= 0 ? "  (pack " + std::to_string(p.pack_id) + ")" : "");
      const std::string note = ready ? (pack_names_[i].empty() ? std::string(T("ready", "siap")) : pack_names_[i])
                                     : std::string(wwe2k14::dlc::StatusName(p.status)) + ": " + p.reason;
      ImGui::PushID(int(i));
      ImGui::BeginDisabled(!ready || !s_.dlc);
      if (Toggle(title.c_str(), on, note.c_str()) && ready) {
        if (on) off.erase(std::remove(off.begin(), off.end(), p.pack_id), off.end());
        else off.push_back(p.pack_id);
        s_.dlc_off = JoinIds(off);
        Save();
      }
      ImGui::EndDisabled();
      ImGui::PopID();
    }
  }

#include "logos_group.inc"  // S113 ANDLOGO: the LOGOS group of the MODS page (members of App)
#include "launcher_revisit.inc"  // S112 LAUNCHOPT: what the pages read from disk, read on page open / app return, not per frame

  // S112 MODSHOME: the MODS page = its home of category tiles (mods_home_group.inc: the tiles, the ARENA VIEWER) or one category's page,
  // which holds what the one MODS page held for it. "< MODS" at its top, or Back, returns to the home.
  void ModsPage() {
    if (mods_cat_ < 0) {
      ModsHome();
      return;
    }
    if (ModsBackRow()) return;
    switch (mods_cat_) {  // ModsPage<Id> (mods_home_group.inc): one per mods_home_core.h LAUNCHER_MODS_CATEGORIES row, or this does not compile
      LAUNCHER_MODS_CATEGORIES(LAUNCHER_MODS_PAGE_CASE)
      default: OpenModsCategory(-1); break;  // (not a category: the home)
    }
  }
#include "mods_home_group.inc"  // S112 MODSHOME: the home, a category page's head, GAMEPLAY (members of App)
#include "trons_page.inc"       // S114 TRONSPHONE: MODS > TRONS (the card, SUPERSTARS / NEW TRONS; members of App)

  // Session 98 (first phone test: the viewer's VIDEOS panel said "No tron export found"): the PC launcher's Build previews, for the
  // phone. The game runs once in its tron export mode (src\tron_export.h: pictures + MP4 videos) and comes back by itself.
  void TronsGroup() {
    GroupTitle(T("TRON PREVIEWS", "PREVIEW TRON"));
    if (trons_running_) {  // Session 98: the export runs behind this launcher (TronExportService)
      const TronsProgress& p = trons_prog_;
      if (p.state == "running") {
        ImGui::TextWrapped(T("Building now: %d / %d  %s%s%s", "Membuat sekarang: %d / %d  %s%s%s"), std::min(p.done + 1, p.total), p.total, p.phase.c_str(),
                           p.phase.empty() ? "" : ": ", p.item.c_str());
        ImGui::ProgressBar(p.Fraction(), ImVec2(-1, D(10)), "");
        Note(p.Detail(Ind()).c_str());
      } else {
        Note(T("Building now: the game is starting.", "Membuat sekarang: game sedang dimulai."));
        ImGui::ProgressBar(0.f, ImVec2(-1, D(10)), "");
      }
      if (p.Stuck()) {  // Session 98 review: a game process that outlived its export (or a hung export) must not block PLAY forever
        ImGui::PushStyleColor(ImGuiCol_Text, kBad);
        ImGui::TextWrapped("%s", T("The export has not moved for over 4 minutes.", "Ekspor tidak bergerak selama lebih dari 4 menit."));
        ImGui::PopStyleColor();
        if (Button(T("STOP THE EXPORT", "HENTIKAN EKSPOR"))) {
          Log("tron previews: STOP pressed (no progress since %.0f, state %s)", p.updated, p.state.c_str());
          platform::KillGame();
          trons_poll_ms_ = 0;  // (the next frame's poll sees the process gone and reports the run)
        }
        Note(T("Ends the game's process. What is made so far stays; build them again to finish.",
                 "Mengakhiri proses game. Yang sudah dibuat tetap ada; buat lagi untuk menyelesaikan."));
        return;
      }
      Note(T("It keeps going in the background; the notification shows the progress. PLAY, the Arena Viewer and another build wait "
             "until it is done.",
             "Lanjut di latar belakang; notifikasi menunjukkan progres. MAIN, Arena Viewer dan build lain menunggu "
             "sampai selesai."));
      Button(T("BUILD TRON PREVIEWS", "BUAT PREVIEW TRON"), false);
      return;
    }
    const int n = TronPreviewCount();
    const int nv = TronVideoCount();
    Note(n > 0 ? (std::to_string(n) + T(" titantron pictures and ", " gambar titantron dan ") + std::to_string(nv) +
                  T(" videos made. The viewer plays them on the stage screens and shows them in ASSETS > VIDEOS.",
                    " video dibuat. Viewer memutarnya di layar panggung dan menampilkannya di ASSETS > VIDEOS.") +
                  (nv == 0 ? T(" No videos yet: build them again for moving screens.", " Belum ada video: buat lagi untuk layar bergerak.") : "")).c_str()
               : T("The viewer's stage screens and its ASSETS > VIDEOS need the titantrons and stage movies. Your own game makes them, once.",
                   "Layar panggung viewer dan ASSETS > VIDEOS-nya butuh titantron dan film panggung. Gamemu sendiri yang membuatnya, sekali."));
    if (!trons_last_.empty()) Note(trons_last_.c_str());  // Session 98: the last run's result and where its time went
    if (Button(n > 0 ? T("BUILD TRON PREVIEWS AGAIN", "BUAT PREVIEW TRON LAGI") : T("BUILD TRON PREVIEWS", "BUAT PREVIEW TRON"), game_ok_ && !TronZipRunning())) StartTronExport();
    Note((std::string(T("The game starts, then decodes every titantron and stage movie into pictures and videos (several minutes, up to about 15). "
          "Once the progress bar moves you can leave the app: a notification shows the progress, and this launcher comes back by "
          "itself. Needs up to about ",
          "Game dimulai, lalu mendekode setiap titantron dan film panggung menjadi gambar dan video (beberapa menit, sampai sekitar 15). "
          "Setelah bar progres bergerak kamu bisa meninggalkan aplikasi: notifikasi menunjukkan progres, dan launcher ini kembali "
          "sendiri. Butuh penyimpanan sampai sekitar ")) + std::to_string(kTronsNeedMb) + T(" MB of storage.", " MB.")).c_str());
    TronZipImportUi();  // Session 98: IMPORT TRON PREVIEWS (ZIP), the PC launcher's EXPORT FOR PHONE
  }

  // ------------------------------------------------------------ Session 98: the tron previews (the PC launcher's Build previews)
  fs::path TronsDir() const { return files_ / "trons"; }  // (the viewer's tron cache: viewer_main.cpp, <files>/trons on Android)
  fs::path TronsPendingPath() const { return files_ / "trons_pending.txt"; }
  // Session 98 (phone tron video): the PNGs (~110 MB on the PC) + the MP4s of every tron and stage movie at the phone's rate (0.2 bits per
  // pixel per frame, src/tron_export.h: ~460 + ~300 MB, scaled from the PC's 691 MB of tron MP4s at 0.3) -> ~0.9 GB; 1 GB asked.
  // An estimate, not measured on a phone.
  static constexpr int kTronsNeedMb = 1000;
  int TronPreviewCount() {
    if (trons_checked_.time_since_epoch().count() != 0) return trons_count_;  // S112 LAUNCHOPT: no clock (ModsReadAgain, ResumeAfterTrons, PollTronZipImport reset it)
    trons_checked_ = std::chrono::steady_clock::now(), trons_count_ = 0, trons_videos_ = 0;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(TronsDir(), ec)) {
      const std::string name = U8(e.path().filename());
      if (name.empty() || !std::isdigit(static_cast<unsigned char>(name[0]))) continue;
      if (name.size() > 4 && name.compare(name.size() - 4, 4, ".png") == 0) ++trons_count_;
      if (name.size() > 4 && name.compare(name.size() - 4, 4, ".mp4") == 0) ++trons_videos_;  // NNN.mp4 / NNN.alpha.mp4
    }
    return trons_count_;
  }
  int TronVideoCount() {  // (counted by TronPreviewCount, called first)
    TronPreviewCount();
    return trons_videos_;
  }
  int trons_videos_ = 0;

  // Session 98 (Jarrod: "needs a progress bar ... a background process with a notification"): the export's progress file
  // (<trons>/progress.json, src/tron_export.h) and its timings (<trons>/timings.json). The export can run behind this launcher: the
  // launcher opens over the game once the export proper has started (LauncherActivity), then follows it here (TronsPoll) and
  // reports the run when the game's process has ended.
  struct TronsProgress {
    std::string state, phase, item, message;
    int done = 0, total = 0, ok = 0;
    double item_frame = 0, item_frames = 0, mb = 0, elapsed = -1, eta = -1;
    double updated = 0;  // when the game last wrote the file (seconds since 1970)
    // Review: the export writes about once a second; no word for 4 minutes while its process lives = stuck (STOP offered).
    bool Stuck() const {
      if (updated <= 0 || state == "starting" || state.empty()) return false;
      const double now = double(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
      return now - updated > 240;
    }
    float Fraction() const {
      if (total <= 0) return 0.f;
      const double part = item_frames > 0 && done < total ? std::min(1.0, item_frame / item_frames) : 0.0;
      return float(std::min(1.0, (done + part) / total));
    }
    std::string Detail(bool ind) const {
      char b[160];
      std::snprintf(b, sizeof b, ind ? "%.0f MB ditulis" : "%.0f MB written", mb);
      std::string s = b;
      if (eta >= 0) s += (ind ? ", sekitar " : ", about ") + std::to_string(std::max(1, int(eta / 60.0 + 0.5))) + (ind ? " mnt lagi" : " min left");
      return s;
    }
  };
  fs::path TronsProgressPath() const { return TronsDir() / "progress.json"; }
  TronsProgress ReadTronsProgress() {
    TronsProgress p;
    try {
      std::ifstream f(TronsProgressPath(), std::ios::binary);
      if (!f) return p;
      const nlohmann::json j = nlohmann::json::parse(f);
      p.state = j.value("state", ""), p.phase = j.value("phase", ""), p.item = j.value("item", ""), p.message = j.value("message", "");
      p.done = j.value("done", 0), p.total = j.value("total", 0), p.ok = j.value("ok", 0);
      p.item_frame = j.value("item_frame", 0.0), p.item_frames = j.value("item_frames", 0.0);
      p.mb = j.value("mb", 0.0), p.elapsed = j.value("elapsed_s", -1.0), p.eta = j.value("eta_s", -1.0);
      p.updated = j.value("updated", 0.0);
    } catch (...) {
      // (caught mid-write is not possible - the file is renamed into place - but an old or broken file reads as empty)
    }
    return p;
  }
  // The last run's totals by phase from timings.json: "decode 4.2 min, encode 3.1 min, ..." (Jarrod's speed work starts from these).
  std::string TronsTimingLine() {
    try {
      std::ifstream f(TronsDir() / "timings.json", std::ios::binary);
      if (!f) return {};
      const nlohmann::json j = nlohmann::json::parse(f);
      const auto& t = j.at("totals");
      auto min = [&](const char* key) { return t.value(key, 0.0) / 60000.0; };
      char b[512];
      std::snprintf(b, sizeof b,
                    Ind() ? "Waktu per langkah%s: decode %.1f mnt, encode %.1f mnt, tulis file %.1f mnt, konversi %.1f mnt, PNG %.1f mnt, "
                            "buka / baca / tutup %.1f mnt, lain-lain %.1f mnt (%.1f mnt total, %d item, %.0f MB)."
                          : "Time by step%s: decode %.1f min, encode %.1f min, file writes %.1f min, conversion %.1f min, PNG %.1f min, "
                            "open / read / close %.1f min, other %.1f min (%.1f min in all, %d items, %.0f MB).",
                    j.value("complete", false) ? "" : (Ind() ? " (run belum selesai)" : " (run not finished)"), min("decode_ms"), min("encode_ms"), min("mux_ms"),
                    min("convert_ms"), min("png_ms"), min("open_ms") + min("read_ms") + min("close_ms"), min("other_ms"),
                    min("wall_ms"), t.value("items", 0), t.value("bytes", 0.0) / 1048576.0);
      return b;
    } catch (...) {
      return {};
    }
  }
  // Once a second while an export runs behind the launcher.
  void TronsPoll() {
    if (!trons_running_) return;
    const uint64_t now = SDL_GetTicks();
    if (now - trons_poll_ms_ < 1000) return;
    trons_poll_ms_ = now;
    trons_prog_ = ReadTronsProgress();
    if (platform::GameAlive()) return;
    trons_running_ = false;
    Log("tron previews: the game's process has ended (progress: %s, %d of %d)", trons_prog_.state.c_str(), trons_prog_.done,
        trons_prog_.total);
    ResumeAfterTrons();
    if (!trons_toast_.empty()) ShowToast(trons_toast_, 10000);
  }
  // Session 98: nothing else starts the game (or the viewer) while an export runs behind the launcher.
  bool TronsBlock(const char* what, const char* what_id) {
    if (TronZipRunning()) {  // Session 98 (review of the zip import): the previews are being replaced
      Log("%s refused: a tron previews import is running", what);
      ShowToast(std::string(T("The tron previews are being imported. ", "Tron preview sedang diimpor. ")) +
                    (Ind() ? what_id : what) + T(" works again when the import finishes.", " bisa dipakai lagi setelah impor selesai."),
                6000);
      return true;
    }
    if (!trons_running_) return false;
    Log("%s refused: the tron export is still running", what);
    const std::string counts = trons_prog_.total > 0 ? " (" + std::to_string(trons_prog_.done) + " of " +
                                                           std::to_string(trons_prog_.total) + " done)"
                                                     : "";
    ShowToast(std::string(T("Tron previews are still being built", "Tron preview masih dibuat")) + counts + ". " +
                  (Ind() ? what_id : what) + T(" works again when they finish", " bisa dipakai lagi setelah selesai") +
                  (trons_prog_.Stuck() ? T(" (it looks stuck: MODS > TRON PREVIEWS has STOP THE EXPORT).",
                                           " (kelihatannya macet: MOD > TRON PREVIEW punya BERHENTIKAN EKSPOR).")
                                       : "."),
              6000);
    return true;
  }
  bool trons_running_ = false;
  uint64_t trons_poll_ms_ = 0;
  TronsProgress trons_prog_;
  std::string trons_last_;  // the last finished run: its result + TronsTimingLine

  void StartTronExport() {
    if (TronsBlock("BUILD TRON PREVIEWS", "MEMBUAT TRON PREVIEW")) return;
    StopPreview();
    if (!game_ok_) {
      GoPage(kGameFiles);
      ShowToast(T("Choose your game files first", "Pilih file game kamu dulu"));
      return;
    }
    if (const std::string pages = check::PageSizeProblem(Ind()); !pages.empty()) {  // (the same refusals as PLAY)
      Log("BUILD TRON PREVIEWS refused: %s", pages.c_str());
      ShowToast(pages, 10000);
      return;
    }
    if (const std::string cpu = check::CpuProblem(Ind()); !cpu.empty()) {
      Log("BUILD TRON PREVIEWS refused: %s", cpu.c_str());
      ShowToast(cpu, 12000);
      return;
    }
    std::error_code ec;
    fs::create_directories(TronsDir(), ec);
    // Room for the pictures and videos (kTronsNeedMb; what is already there is written over, so it counts as room)
    {
      uint64_t have = 0;
      for (const auto& e : fs::recursive_directory_iterator(TronsDir(), ec))
        if (e.is_regular_file(ec)) have += e.file_size(ec);
      const auto space = fs::space(files_, ec);
      const uint64_t need = kTronsNeedMb * 1024ull * 1024ull;
      if (!ec && space.available + have < need) {
        const std::string why = std::string(T("Not enough free storage for the tron previews: they need about ",
                                              "Ruang kosong tidak cukup untuk tron preview: butuh sekitar ")) +
                                  std::to_string(kTronsNeedMb) + " MB, " +
                                  std::to_string((unsigned long long)((space.available + have) / (1024 * 1024))) +
                                  T(" MB free", " MB kosong");
        Log("BUILD TRON PREVIEWS refused: %s", why.c_str());
        ShowToast(why, 10000);
        return;
      }
    }
    // A killed or crashed run must not leave the last run's index.json to report "ready" (ResumeAfterTrons)
    fs::remove(TronsDir() / "index.json", ec);
    // Session 98: a fresh progress file ("starting": LauncherActivity brings the game forward until the export proper runs) and no
    // old timings to report as this run's.
    fs::remove(TronsDir() / "timings.json", ec);
    std::ofstream(TronsProgressPath(), std::ios::trunc) << "{\"state\": \"starting\"}\n";
    trons_last_.clear();
    // The Play's graphics arguments (the phone's own: the game must boot as it does for a Play), no match to jump into, no Safe Mode
    // trial; sound off (the game is held still while it decodes).
    std::vector<std::string> args = GameArgs(s_, MakeContext(-1));
    LogoSlotsBeforeRun(args);  // S113 LOGOSLOTS-F: the run's logo slot count (the one-time backup first)
    args.push_back("--wwe2k14_tron_export=" + U8(TronsDir()));
    args.push_back("--wwe2k14_tron_export_media_mp4=true");  // Session 98 (phone tron video): the stage movies as MP4 too (the PC's Build previews)
    args.push_back("--audio_mute=true");
    std::ofstream(TronsPendingPath(), std::ios::trunc) << "tron export " << kVersion << "\n";
    trons_pending_ = true;
    Save();
    std::string line;
    for (const auto& a : args) line += " " + a;
    Log("BUILD TRON PREVIEWS:%s", line.c_str());
    platform::TouchChoice t;
    t.mode = 2;  // (TouchOverlay.MODE_OFF: nothing to play)
    platform::StartGame(args, address_, t);
  }
  // At the launcher's start: the tron export that was running has ended (or the game died). Not a player run (LadderStart).
  void ResumeAfterTrons() {
    std::error_code ec;
    trons_pending_ = fs::exists(TronsPendingPath(), ec);
    if (!trons_pending_) {
      if (trons_last_.empty()) trons_last_ = TronsTimingLine();  // Session 98: the last run's numbers on the MODS page
      return;
    }
    // Session 98: the launcher opened over a running export (LauncherActivity): follow it (TronsPoll) instead of reporting it.
    if (platform::GameAlive()) {
      trons_running_ = true;
      trons_ended_ = true;  // (the game run the black box describes is this export, not a player's run: LadderStart leaves it out)
      trons_prog_ = ReadTronsProgress();
      trons_poll_ms_ = SDL_GetTicks();
      Log("tron previews: the export is still running (%s, %d of %d): following it", trons_prog_.state.c_str(), trons_prog_.done,
          trons_prog_.total);
      return;
    }
    fs::remove(TronsPendingPath(), ec);
    trons_pending_ = false;
    trons_ended_ = true;
    trons_checked_ = {};  // (count the files again: the export has just written them)
    const int n = TronPreviewCount();
    bool index = fs::exists(TronsDir() / "index.json", ec);
    const TronsProgress p = ReadTronsProgress();
    Log("tron previews: the export run ended: %d tron pictures, index.json %s, progress %s (%d of %d, %d ok)", n,
        index ? "written" : "missing", p.state.c_str(), p.done, p.total, p.ok);
    const std::string timing = TronsTimingLine();
    if (!timing.empty()) Log("tron previews: %s", timing.c_str());
    // (shown in Start together with the last run's own line: a crashed export must not lose either)
    const bool ind = Ind();
    trons_toast_ = index && n > 0 ? std::string(ind ? "Preview tron siap: " : "Tron previews ready: ") + std::to_string(n) +
                                        (ind ? " titantron" : " titantrons") +
                                        (p.total > 0 ? " (" + std::to_string(p.ok) + (ind ? " dari " : " of ") + std::to_string(p.total) +
                                                       (ind ? " item dibuat)" : " items made)") : "")
                                  : n > 0 ? std::string(ind ? "Preview tron: run berhenti lebih awal (" : "Tron previews: the run ended early (") +
                                                std::to_string(n) + (ind ? " gambar sejauh ini" : " pictures so far") +
                                                (p.total > 0 ? ", " + std::to_string(p.done) + (ind ? " dari " : " of ") + std::to_string(p.total) +
                                                               (ind ? " item" : " items") : "") +
                                                (ind ? "): buat lagi untuk menyelesaikan" : "): build them again to finish")
                                          : std::string(ind ? "Preview tron: tidak ada yang dibuat (lihat SHARE untuk log game)"
                                                            : "Tron previews: none were made (see SHARE for the game's log)");
    trons_last_ = std::string(ind ? "Build terakhir: " : "Last build: ") + trons_toast_.substr(trons_toast_.find(':') + 2) + (timing.empty() ? "" : ". " + timing);
  }
  std::string trons_toast_;
  // S112 SCROLLFEEL review: trons_pending.txt as the launcher last wrote / read it (the launcher is its only writer and remover:
  // ResumeAfterTrons reads it at Start, StartTronExport writes it, ResumeAfterTrons removes it), so the MODS page does not stat it
  // every frame. (LauncherActivity's Java reads it, never writes it.)
  bool trons_pending_ = false;
  bool trons_ended_ = false;
  std::chrono::steady_clock::time_point trons_checked_{};
  int trons_count_ = 0;

  // ------------------------------------------------------------ Session 98: IMPORT TRON PREVIEWS (ZIP)
  // Jarrod: "could we have it export a zip that the phone launcher takes in? ... the easiest way for people to get it from their PC
  // games to their phone game". The PC launcher's Trons -> Export for phone... makes one zip (src/tron_zip.h); this takes it in:
  // Android's picker, the zip read in place (/proc/self/fd/N), checked (manifest, names, sizes, free space), unpacked next to the
  // old previews and swapped in only when complete (tron_zip::Import), on a thread with a progress bar.
  struct TronZipJob {
    tron_zip::Progress prog;
    std::atomic<bool> done{false};
    std::string err, name;  // (err written by the thread before `done`)
    tron_zip::ImportResult result;
  };
  std::shared_ptr<TronZipJob> tronzip_;
  bool TronZipRunning() const { return tronzip_ && !tronzip_->done; }
  void TronZipImportUi() {
    const bool running = TronZipRunning();
    const bool exporting = trons_running_ || trons_pending_;
    if (Button(T("IMPORT TRON PREVIEWS (ZIP)", "IMPOR PREVIEW TRON (ZIP)"), !running && !exporting)) platform::PickTronZip();
    if (running) {
      const uint64_t t = tronzip_->prog.total, d = tronzip_->prog.done;
      ImGui::ProgressBar(t ? float(double(d) / double(t)) : 0.f, ImVec2(-1, D(10)), "");
      Note(t ? (std::string(T("Importing ", "Mengimpor ")) + tronzip_->name + ": " + std::to_string(d >> 20) + T(" of ", " dari ") + std::to_string(t >> 20) + " MB").c_str()
             : (std::string(T("Checking ", "Memeriksa ")) + tronzip_->name + "...").c_str());
    } else {
      Note(T("Already built them on your PC? In the PC launcher's MODS > TRONS, press Export for phone..., copy the zip to this "
             "phone and pick it here: no need to build them again. It replaces the previews above.",
             "Sudah dibuat di PC? Di MODS > TRONS launcher PC, tekan Export for phone..., salin zip ke HP ini dan pilih di sini: "
             "tidak perlu membuatnya lagi. Ini mengganti preview di atas."));
    }
  }
  void StartTronZipImport(const std::string& address, const std::string& name) {
    if (TronZipRunning()) return;
    if (trons_running_ || trons_pending_) {
      ShowToast(T("The tron previews are being built: import the zip when that has finished.",
                      "Preview tron sedang dibuat: impor zip setelah selesai."), 6000);
      return;
    }
    const std::string path = platform::OpenPickedZip(address);
    if (path.empty()) {
      Log("IMPORT TRON PREVIEWS: %s cannot be read in place", address.c_str());
      ShowToast(T("That zip cannot be read here. Copy it to the phone's own storage (Download, for example) and pick it from there.",
                      "Zip itu tidak bisa dibaca di sini. Salin ke penyimpanan HP sendiri (Download, misalnya) dan pilih dari sana."), 10000);
      return;
    }
    auto job = std::make_shared<TronZipJob>();
    job->name = name.empty() ? std::string(Ind() ? "zip-nya" : "the zip") : name;
    tronzip_ = job;
    Log("IMPORT TRON PREVIEWS: %s (%s)", job->name.c_str(), address.c_str());
    std::thread([job, path, dir = TronsDir(), ind = Ind()] { wwe2k14::NameThread(L"mob_trons");
      try {
        job->err = tron_zip::Import(path, dir, job->result, &job->prog);
      } catch (const std::exception& e) {
        job->err = std::string(ind ? "impor berhenti: " : "the import stopped: ") + e.what();
      } catch (...) {
        job->err = ind ? "impor berhenti" : "the import stopped";
      }
      job->done = true;
    }).detach();
  }
  // Each frame: an import that has ended gets its note once.
  void PollTronZipImport() {
    if (!tronzip_ || !tronzip_->done || tronzip_reported_ == tronzip_.get()) return;
    tronzip_reported_ = tronzip_.get();
    platform::ClosePickedZip();
    trons_checked_ = {};  // (counted again)
    const auto& r = tronzip_->result;
    if (!tronzip_->err.empty()) {
      Log("IMPORT TRON PREVIEWS failed: %s", tronzip_->err.c_str());
      ShowToast(std::string(T("Tron previews not imported: ", "Preview tron tidak diimpor: ")) + tronzip_->err, 10000);
      return;
    }
    Log("IMPORT TRON PREVIEWS: %d files (%d videos, %d pictures, %llu bytes) from %s made %s; %d other files skipped", r.counts.files,
        r.counts.videos, r.counts.pictures, (unsigned long long)r.counts.bytes, r.source.c_str(), r.created.c_str(), r.skipped);
    const std::string from = r.source == "pc" ? (Ind() ? "PC kamu" : "your PC")
                             : r.source == "phone" ? (Ind() ? "HP lain" : "another phone")
                                                   : (Ind() ? "zip" : "the zip");
    ShowToast(std::string(T("Imported ", "Diimpor ")) + std::to_string(r.counts.videos) +
                  T(" videos from ", " video dari ") + from + " (" + std::to_string(r.counts.pictures) +
                  T(" pictures)", " gambar)"),
              8000);
  }
  const void* tronzip_reported_ = nullptr;
  // Session 98 (Superstar Importer; Jarrod: "as simple as an on and off switch, similar to our custom music and Trons" and "a table
  // that lists the superstars added"): USE MY SUPERSTARS, the importer (the viewer's --importer mode in ViewerActivity), and the pack's
  // list (<files>/mods/superstars, the importer core's LoadPack) with EDIT / REMOVE per superstar. The importer's own ON / OFF switch is
  // this setting (it edits the "superstars" key of this launcher's settings file; the key is read back when the launcher comes back to
  // the front: Revisit, launcher_revisit.inc).
  importer::PackState stars_;
  std::string stars_err_;
  std::chrono::steady_clock::time_point stars_checked_{};
  int stars_sel_ = -1;
  bool stars_confirm_ = false;
  std::string ModsDir() const { return U8(uf_.root / "mods"); }
  std::string stars_sig_;
  // ---- Session 101 (lane 199, Jarrod: "as simple as possible to add characters"): the imported superstars before PLAY, the PC
  // launcher's rule (launcher_main.cpp StarsBeforeStart): with USE MY SUPERSTARS on, the pack is checked against the DLC this PLAY gives
  // the game (MakeContext / GameArgs: USE MY DLC + <files>/dlc + the switched-off packs) by the game's own rule (src\importer\
  // pack_fit.h); when the list changed, was never built or no longer fits, it is rebuilt here first, then the game starts.
  importer::PlayCheck stars_fit_;
  std::string stars_fit_key_, stars_last_;
  importer::slots::SeatTotal stars_seats_;  // S110 SEAT-C: SeatCount and the old pack's conversion state (read with the check, StarsFit)
  importer::Migration stars_mig_ = importer::Migration::None;
  uint64_t stars_seats_landed_ = 0;  // S112 LAUNCHOPT review: importer::SeatCountsLanded when SeatCount was last asked
  struct StarsJob {
    std::atomic<int> state{1};  // 1 building, 2 done, 3 failed
    std::atomic<float> frac{0};
    std::mutex m;
    std::string phase, err;
    std::vector<std::string> moves;  // (review S5b) slot moves, said to the player
  };
  std::shared_ptr<StarsJob> stars_job_;
  int stars_wm30_ = -1;
  std::string stars_why_, stars_fail_;
  bool stars_card_ = false, stars_skip_once_ = false, stars_without_once_ = false;
  std::string StarsDlcDir() const {  // (MakeContext + GameArgs: the folder only when USE MY DLC is on and it exists)
    std::error_code ec;
    return s_.dlc && fs::is_directory(DlcDir(), ec) ? U8(DlcDir()) : std::string();
  }
  std::string StarsDlcOff() const { return JoinIds(ParseIds(s_.dlc_off)); }
  // true = this PLAY waits for the build (PollStars plays when it is done)
  bool StarsBeforePlay(int wm30) {
    std::error_code ec;
    if (!s_.superstars || !fs::is_directory(uf_.root / "mods" / "superstars", ec)) return false;  // (MakeContext: no folder = no flag)
    const importer::PlayCheck c = importer::CheckBeforePlay(ModsDir(), StarsDlcDir(), StarsDlcOff());
    if (!c.build) return false;
    importer::PackState st;
    std::string err;
    if (!importer::LoadPack(ModsDir(), st, err)) return false;
    Log("superstars: %s Building the pack before PLAY (%zu superstar(s))", c.why.c_str(), st.stars.size());
    stars_wm30_ = wm30, stars_why_ = c.why, stars_fail_.clear(), stars_card_ = true;
    auto j = stars_job_ = std::make_shared<StarsJob>();
    const std::string mods = ModsDir(), root = read_path_, dlc = StarsDlcDir(), off = StarsDlcOff();
    std::thread([j, st, mods, root, dlc, off] { wwe2k14::NameThread(L"mob_import");
      launcher::GameFiles g;
      g.SetRoot(fs::u8path(root));
      std::string e;
      bool ok = false;
      try {
        ok = importer::BuildPack(mods, g, dlc, st, [j](float f, const char* phase) {
          j->frac = f;
          std::lock_guard<std::mutex> lk(j->m);
          j->phase = phase ? phase : "";
        }, e, off);
      } catch (const std::exception& x) {
        e = x.what();
      }
      std::vector<std::string> moves = ok ? importer::LastBuildMoves() : std::vector<std::string>();
      std::lock_guard<std::mutex> lk(j->m);
      j->err = e, j->moves = std::move(moves);
      j->state = ok ? 2 : 3;
    }).detach();  // (Busy() keeps the loop awake while it runs: review B1)
    return true;
  }
  void PollStars() {  // once per frame
    if (!stars_job_ || stars_job_->state == 1) return;
    std::string err, moved;
    {
      std::lock_guard<std::mutex> lk(stars_job_->m);
      err = stars_job_->err;
      for (const std::string& m : stars_job_->moves) moved += (moved.empty() ? "" : " ") + m;
    }
    const bool ok = stars_job_->state == 2;
    stars_job_.reset();
    stars_sig_.clear(), stars_fit_key_.clear();
    if (ok && !moved.empty()) Log("superstars: %s", moved.c_str()), ShowToast(moved, 10000);  // (review S5b)  // (the SUPERSTARS list and its sentence are read again)
    if (!ok) {
      stars_fail_ = err.empty() ? std::string(Ind() ? "build berhenti" : "the build stopped") : err;
      Log("superstars: the build failed: %s", stars_fail_.c_str());
      return;  // (the card says so: PLAY WITHOUT THEM / CANCEL)
    }
    Log("superstars: the pack is built; PLAY goes on");
    stars_card_ = false;
    stars_skip_once_ = true;  // (never a second build for the same PLAY: the game's own verdict file reports anything left)
    Play(stars_wm30_);
    stars_skip_once_ = false;
  }
  std::string StarsSig() const {  // <mods>/superstars: file names, sizes, times (the PC launcher's rule)
    std::string sig;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(uf_.root / "mods" / "superstars", ec)) {
      std::error_code e2;
      // (S110 SEAT-C: the folders too: the library\ folder's time moves when a character is added or removed; a folder has no size)
      sig += U8(e.path().filename()) + ":" + std::to_string(e.is_regular_file(e2) ? fs::file_size(e.path(), e2) : 0) + ":" +
             std::to_string(static_cast<long long>(fs::last_write_time(e.path(), e2).time_since_epoch().count())) + ";";
    }
    return sig;
  }
  // Session 101 (lane 199): whether they are in the game, and the one thing to do when not (the PC launcher's sentences). S112 LAUNCHOPT
  // review: asked when the pack is read (page open, app return, a remove, a build: SuperstarsGroup) and when a background seat count lands
  // (importer::SeatCountsLanded), not every 2 s. (S112 GAPSEATS review) the build's own seat count on the game files, counted in the
  // background, counted again on a new key.
  void StarsFit() {
    stars_seats_landed_ = importer::SeatCountsLanded();  // (before the ask: a count that lands after it moves the number again)
    const std::string key = stars_sig_ + "|" + StarsDlcDir() + "|" + StarsDlcOff();
    stars_seats_ = importer::SeatCount(ModsDir(), read_path_, StarsDlcDir(), StarsDlcOff(), key != stars_fit_key_);
    if (key == stars_fit_key_) return;
    stars_fit_key_ = key;
    stars_mig_ = importer::MigrationState(ModsDir());
    stars_fit_ = importer::CheckBeforePlay(ModsDir(), StarsDlcDir(), StarsDlcOff());
    stars_last_ = stars_fit_.build ? std::string() : importer::LastGameProblem(ModsDir());
  }
  void SuperstarsGroup() {
    const auto now = std::chrono::steady_clock::now();
    // (importer review: the pack is read again only when its folder changed) S112 LAUNCHOPT: the folder is listed when the page opens or
    // the app comes back (ModsReadAgain), after a remove and after a build (stars_sig_ cleared), not every second while the page draws.
    if (stars_checked_.time_since_epoch().count() == 0 || stars_sig_.empty()) {
      stars_checked_ = now;
      const std::string sig = StarsSig();
      if (sig != stars_sig_ || stars_sig_.empty()) {
        stars_sig_ = sig.empty() ? std::string("-") : sig;
        stars_err_.clear();
        if (!importer::LoadPack(ModsDir(), stars_, stars_err_)) stars_ = importer::PackState();
        if (stars_sel_ >= int(stars_.stars.size())) stars_sel_ = -1;
        stars_order_ = importer::screen::DisplayOrder(stars_.stars);  // S112 LAUNCHOPT: made with the pack (it was sorted every frame)
      }
      StarsFit();  // S112 LAUNCHOPT review: the check and the seat count with the pack's read (the DLC settings / game files may have changed)
    } else if (importer::SeatCountsLanded() != stars_seats_landed_) {
      StarsFit();  // (a background seat count landed: its number; the 2-s ask is gone)
    }
    GroupTitle(T("SUPERSTARS", "SUPERSTAR"));
    Note(T("Community characters (.pac, or a .zip that holds them) added to the roster as new superstars (DOWNLOADED SUPERSTARS).",
           "Karakter komunitas (.pac, atau .zip yang berisi mereka) ditambahkan ke roster sebagai superstar baru (DOWNLOADED SUPERSTARS)."));
    if (Toggle(T("USE MY SUPERSTARS", "PAKAI SUPERSTAR SAYA"), s_.superstars, s_.superstars ? T("On: your pack is in the game", "Aktif: paketmu ada di game") : T("Off: the game's own roster only", "Mati: hanya roster game sendiri"))) Save(false);
    const bool stars_free = !stars_job_;  // Session 101 (review S3): nothing edits the pack while a PLAY builds it
    if (Button(T("IMPORT MANY", "IMPOR BANYAK"), game_ok_ && !TronZipRunning() && stars_free)) StartViewer({"--importer", "--importer-bulk"});
    char head[96];
    std::snprintf(head, sizeof head, "%s", importer::screen::CountLine(stars_.stars, stars_seats_).c_str());  // S110 SEAT-C: "N imported, S of M seated"
    Note(head);
    if (!stars_.stars.empty() && !s_.superstars) Note(T("USE MY SUPERSTARS is off: switch it on to put them in the game.",
                                                        "PAKAI SUPERSTAR SAYA mati: nyalakan untuk memasukkannya ke game."));
    else if (!stars_.stars.empty() && stars_fit_.build) Note((stars_fit_.why + std::string(T(" PLAY builds them into the game first.", " MAIN memasukkannya ke game dulu."))).c_str());
    else if (!stars_.stars.empty() && !stars_last_.empty()) Note(stars_last_.c_str());  // (S110 SEAT-C: the sentence says what to do)
    else if (!stars_fit_.why.empty()) Note((stars_fit_.why + (stars_fit_.build && s_.superstars ? std::string(T(" PLAY takes it out first.", " MAIN mengeluarkannya dulu.")) : "")).c_str());
    if (stars_mig_ == importer::Migration::Kept) Note(importer::screen::MigrationLine(stars_mig_).c_str());  // (while it is pending, the check above says it)
    for (const size_t oi : stars_order_) {  // (S110 SEAT-C: seated first, in seat order; then not seated, by name: DisplayOrder, made with the pack)
      const int i = int(oi);
      const importer::Superstar& x = stars_.stars[oi];
      char label[160], note[160];
      if (x.slot >= 0) std::snprintf(label, sizeof label, "%d   %s", x.slot, x.name.c_str());
      else std::snprintf(label, sizeof label, T("NOT SEATED   %s", "TANPA SLOT   %s"), x.name.c_str());
      std::snprintf(note, sizeof note, T("based on %s", "berdasarkan %s"), assets::CharacterLabel(x.base_id).c_str());
      ImGui::PushID(i);
      if (Choice(label, stars_sel_ == i, note)) stars_sel_ = stars_sel_ == i ? -1 : i;
      ImGui::PopID();
      if (stars_sel_ == i) {
        if (x.slot < 0) Note(importer::screen::NotSeatedWhy(importer::screen::SeatedCount(stars_.stars), stars_seats_.seats, int(stars_.stars.size())).c_str());
        if (Button(T("EDIT IN THE IMPORTER", "EDIT DI IMPORTER"), game_ok_ && stars_free)) {
          // (S110 SEAT-C review: by his library key, as the PC launcher; one with no seat has no slot; an old pack's entry has no key yet)
          if (!x.key.empty()) StartViewer({"--importer", "--importer-edit", x.key});
          else if (x.slot >= 0) StartViewer({"--importer", "--importer-edit", std::to_string(x.slot)});
          else StartViewer({"--importer"});
        }
        if (!stars_confirm_) {
          if (Button(T("REMOVE FROM THE PACK", "HAPUS DARI PAKET"), stars_free)) stars_confirm_ = true;
        } else {
          Note(T("Remove this superstar? This deletes the library folder made for the game. The source file you imported stays in the mods folder.",
               "Hapus superstar ini? Ini menghapus folder library yang dibuat untuk game. File sumber yang kamu impor tetap ada di folder mod."));
          if (Button(T("YES, REMOVE", "YA, HAPUS"), stars_free)) {
            importer::PackState st;
            std::string err;
            // (importer review: by slot, read fresh - the importer may have changed the list since)
            const int slot = x.slot;
            const std::string key = x.key;  // (S110 SEAT-C: by his key; one with no seat has no slot)
            const bool read = importer::LoadPack(ModsDir(), st, err);
            const auto it = std::find_if(st.stars.begin(), st.stars.end(), [slot, &key](const importer::Superstar& y) { return !key.empty() ? y.key == key : slot >= 0 && y.slot == slot; });
            if (read && it != st.stars.end()) {
              st.stars.erase(it);
              st.needs_build = true;
              if (!importer::SavePack(ModsDir(), st, err)) ShowToast(std::string(T("Not removed: ", "Tidak dihapus: ")) + err, 5000);
            } else ShowToast(std::string(T("Not removed: ", "Tidak dihapus: ")) + (err.empty() ? std::string(T("he is no longer in the pack", "dia sudah tidak ada di paket")) : err), 5000);
            stars_sel_ = -1, stars_confirm_ = false, stars_checked_ = {}, stars_sig_.clear();
            break;  // (the list changed under the loop)
          }
          if (Button(T("CANCEL", "BATAL"))) stars_confirm_ = false;
        }
      }
    }
    if (!stars_err_.empty()) Note(stars_err_.c_str());
  }
  // ------------------------------------------------------------ Lane 286 (Jarrod, 2026-11-13: "custom music should come to Android as
  // well"): the PC launcher's MUSIC tab for the phone. USE MY MUSIC; NEW SONGS (extra entries at the end of the game's MUSIC list in
  // Create-an-Entrance: ADD SONGS through Android's file picker, RENAME in a text box, REMOVE); WRESTLERS' THEMES (replace one wrestler's
  // own theme with a NEW SONG or a picked file). The files and rules are the PC's (music_mods.h).
  //
  // Lane 297 (Jarrod: "clean and functional", the PC launcher's look): the LIBRARY, <mods>/music/library/, the same folder and
  // choices.txt as the in-game picker. A row per song: the album art (or a record drawn in code) with a PLAY button over it, title /
  // artist / duration, loudness and the gain the importer applied. Every song goes through src\audio_import (decode, normalise to the
  // game's loudness, tags + art): a file it refuses is refused with its sentence and nothing is added. The work runs on the model's
  // worker thread (music_library.h); a row says "converting..." until it has answered. The preview plays the normalised copy through
  // the SDL player of lane 286 (src\music_sdl_player.h) and starts ONLY from the play button, never on hover / focus.
  fs::path MusicMods() const { return uf_.root / "mods"; }
  std::vector<music::NewSong> songs_;
  std::vector<char> songs_work_;  // 1 = not converted yet (queued once)
  std::vector<char> songs_ready_;  // 1 = the importer has converted it (the game plays the cache copy)
  std::chrono::steady_clock::time_point songs_checked_{};
  int song_sel_ = -1;  // a NEW SONG's id
  bool song_confirm_ = false, themes_open_ = false;
  int theme_sel_ = -1;  // a character id
  // lane 297
  std::unique_ptr<musiclib::Library> mlib_;
  musiclib::PreviewState preview_;
  // (heap, never deleted: its worker thread is detached and holds 	his; a destructor could run under it at exit)
  music_sdl::Player* preview_player_ = new music_sdl::Player([] { return 0.85f; });
  int preview_seq_ = 0;  // the id of the preview that was last started (the player says which id it plays)
  bool preview_seen_ = false;
  uint64_t preview_started_ms_ = 0;
  std::string lib_sel_;
  bool lib_confirm_ = false;
  std::map<std::string, Texture> thumbs_;  // album art by thumbnail path (a null texture = unreadable, not retried)
  int thumb_loads_ = 0;
  bool test_played_ = false;
  int last_pending_ = 0;
  bool lib_started_ = false;  // the launcher-start conversion of songs with no current cache copy has been queued
  std::set<std::string> check_queued_;
  std::chrono::steady_clock::time_point lib_checked_{};

  musiclib::Library& Lib() {
    if (!mlib_) {
      mlib_ = std::make_unique<musiclib::Library>(MusicMods());
      mlib_->SetOnInstalled([](const std::string& p) { platform::SourceInstalled(p); });
    }
    return *mlib_;
  }
  bool MusicHasContent() const {
    std::error_code ec;
    for (const fs::path& dir : {music::NewSongsDir(MusicMods()), musiclib::LibraryDir(MusicMods())})
      for (const auto& e : fs::directory_iterator(dir, ec))
        if (e.is_regular_file(ec) && music::IsSongFile(e.path())) return true;
    return music::HasAnyTheme(MusicMods());
  }
  void RefreshSongs(bool force = false) {
    const auto now = std::chrono::steady_clock::now();
    if (!force && songs_checked_.time_since_epoch().count() != 0) return;  // S112 LAUNCHOPT: no clock (ModsReadAgain and the worker reset it)
    songs_checked_ = now;
    songs_ = music::ReadNewSongs(MusicMods());
    songs_ready_.assign(songs_.size(), 0);
    songs_work_.assign(songs_.size(), 0);
    for (size_t i = 0; i < songs_.size(); ++i)
      if (songs_[i].present)
      {
        const audio_import::Imported l = audio_import::Lookup(music::NewSongsDir(MusicMods()) / fs::u8path(songs_[i].file), musiclib::CacheDir(MusicMods()));
        songs_ready_[i] = l.ok;
        songs_work_[i] = !l.ok && l.err.empty();  // refused songs are not work: the importer has said no
      }
    // a new song with no current cache copy (cache version bump, dropped in by hand) converts NOW with the progress card, not in the game
    {
      std::vector<fs::path> todo;
      for (size_t i = 0; i < songs_.size(); ++i)
        if (songs_[i].present && songs_work_[i] && check_queued_.insert(songs_[i].file).second)
          todo.push_back(music::NewSongsDir(MusicMods()) / fs::u8path(songs_[i].file));
      if (!todo.empty()) Lib().Check(std::move(todo));
    }
    if (song_sel_ >= 0 && std::none_of(songs_.begin(), songs_.end(), [&](const music::NewSong& s) { return s.present && s.id == song_sel_; }))
      song_sel_ = -1, song_confirm_ = false;
  }
  void RefreshLibrary(bool force = false) {
    const auto now = std::chrono::steady_clock::now();
    if (!force && lib_checked_.time_since_epoch().count() != 0) return;  // S112 LAUNCHOPT: no clock (ModsReadAgain and the worker reset it)
    lib_checked_ = now;
    Lib().Refresh();
    lib_entries_stale_ = true;  // (MusicGroup copies the new list once)
  }

  // ---- every frame: what the worker has to say, the preview's state, the album-art budget
  void PollMusic() {
    thumb_loads_ = 0;
    if (thumbs_.size() > 300) {  // before anything is drawn this frame: a texture is never destroyed under the draw list
      for (auto& kv : thumbs_) kv.second.Reset();
      thumbs_.clear();
    }
    // launcher start: convert what has no current cache copy, before PLAY. S112 LAUNCHOPT: from the second frame (the first picture is
    // not held for the folder scans; a tap needs three frames to press, so this still runs before any PLAY).
    if (!lib_started_ && !files_.empty() && s_.music && test_.page < 0 && ImGui::GetFrameCount() > 1) {
      lib_started_ = true;
      RefreshLibrary(true);
      RefreshSongs(true);
    }
    if (mlib_) {
      mlib_->SetInd(Ind());  // the worker's toasts follow the picked language
      const int pend = mlib_->Pending();  // a song finished: list it again at once
      if (pend != last_pending_) last_pending_ = pend, lib_checked_ = {}, songs_checked_ = {}, theme_of_.clear();  // (S112 LAUNCHOPT: + NEW SONGS, themes)
      for (const musiclib::Message& m : mlib_->TakeMessages()) {
        Log("music: %s", m.text.c_str());
        ShowToast(m.text, 6000);
        if (m.ok && !s_.music) s_.music = true, Save(false), ShowToast(m.text + T(". USE MY MUSIC is now on.", ". PAKAI MUSIK SAYA sekarang aktif."), 6000);
        lib_checked_ = {}, songs_checked_ = {}, theme_of_.clear();  // (S112 LAUNCHOPT: a theme may have been given or set)
      }
    }
    if (test_.music_play >= 0) {  // the PC picture sheets: song N drawn as playing, no sound
      if (!test_played_ && mlib_ && mlib_->Pending() == 0) {
        const auto v = mlib_->Entries();
        if (size_t(test_.music_play) < v.size() && v[size_t(test_.music_play)].state == musiclib::State::kReady)
          preview_.OnPlayButton(v[size_t(test_.music_play)].file), test_played_ = true;
      }
      return;
    }
    if (!preview_.playing().empty()) {
      const int now_playing = preview_player_->Playing();
      if (now_playing == preview_seq_) preview_seen_ = true;
      else if (preview_seen_) preview_.OnEnded(), preview_seen_ = false;  // the song finished
      else if (SDL_GetTicks() - preview_started_ms_ > 3000) {              // it never started
        const std::string why = preview_player_->LastError();
        preview_.OnEnded();
        ShowToast(why.empty() ? T("That song could not be played", "Lagu itu tidak bisa diputar") : why, 5000);
      }
    }
    if ((page_ != kMods || mods_cat_ != mods_home::kMusic) && !preview_.playing().empty()) StopPreview();  // (the sidebar and the other pages are silent; S112 MODSHOME: MODS > MUSIC only)
  }
  // The PC test's shot waits until the library has answered (the worker thread is slower than the shot's few frames).
 public:
  void OnBackground() { backgrounded_ = true; StopPreview(); }  // the app went to the background (lane 297)
  void OnForeground() { backgrounded_ = false; Revisit(); }  // S105 A10; S112 LAUNCHOPT: Revisit (launcher_revisit.inc; the touch editor's file too)
  bool TestHold() const { return !test_.music_busy && mlib_ && mlib_->Pending() > 0; }
  bool MusicBusy() const { return !preview_.playing().empty() || (mlib_ && mlib_->Pending() > 0); }
 private:
  // The conversion card: "Converting songs: song 2 of 5", the song's name, a bar, CANCEL. On every page while the worker has work, so
  // ADD A SONG / PICK A FILE / GIVE HIM and the launcher-start conversion all show the same thing (and PLAY waits for it).
  void MusicProgressCard(ImVec2 size) {
    if (!mlib_) return;
    musiclib::Library::Progress pr = mlib_->Snapshot();
    if (test_.music_busy) {  // the PC picture sheet: a made-up state (song 3 of 5, 40 %), the conversion itself is too quick to catch
      pr.active = true, pr.done = 2, pr.total = 5, pr.name = "Kingdom (Entrance Remix).m4a", pr.stage = "normalising", pr.frac = 0.4f;
    }
    if (!pr.active) return;
    const float w = std::min(size.x - D(32), D(540));
    ImGui::SetNextWindowPos(ImVec2(size.x / 2, safe_max_.y - D(16)), ImGuiCond_Always, ImVec2(0.5f, 1.f));
    ImGui::SetNextWindowSize(ImVec2(w, 0));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.051f, 0.051f, 0.051f, 0.97f));  // #0D0D0D
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.839f, 0.0f, 0.0f, 1.0f));        // #D60000
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, D(1.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::Begin("##musicprog", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    char head[96];
    std::snprintf(head, sizeof head, T("Converting songs: song %d of %d", "Mengonversi lagu: lagu %d dari %d"), std::min(pr.done + 1, std::max(pr.total, 1)), std::max(pr.total, 1));
    ImGui::TextUnformatted(head);
    ImGui::PushStyleColor(ImGuiCol_Text, kDim);
    ImGui::TextUnformatted(pr.name.empty() ? "..." : pr.name.c_str());
    ImGui::PopStyleColor();
    const ImVec2 b0 = ImGui::GetCursorScreenPos();
    const float bw = ImGui::GetContentRegionAvail().x, bh = D(10);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(b0, ImVec2(b0.x + bw, b0.y + bh), kTrackGray);
    const float seg = pr.total > 0 ? bw / float(pr.total) : bw;
    dl->AddRectFilled(b0, ImVec2(b0.x + seg * float(pr.done), b0.y + bh), kGold);
    // the song in progress: its fraction when the importer reports one, else a pulse (it has not said how far it is)
    const float cur = pr.frac >= 0 ? pr.frac : 1.f;
    const int pulse = pr.frac >= 0 ? 255 : int(150 + 90 * std::sin(double(SDL_GetTicks()) / 220.0));
    dl->AddRectFilled(ImVec2(b0.x + seg * float(pr.done), b0.y), ImVec2(b0.x + seg * (float(pr.done) + cur), b0.y + bh),
                      IM_COL32(240, 161, 0, pulse));
    ImGui::Dummy(ImVec2(0, bh + D(4)));
    if (!pr.stage.empty()) {
      ImGui::PushStyleColor(ImGuiCol_Text, kDim);
      ImGui::Text("%s%s", pr.stage.c_str(), pr.frac >= 0 ? (" " + std::to_string(int(pr.frac * 100)) + "%").c_str() : "...");
      ImGui::PopStyleColor();
    }
    if (ImGui::Button(T("CANCEL", "BATAL"), ImVec2(D(130), D(44))) && !drag_cancelled_) mlib_->Cancel();
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
  }
  bool MusicBlocked() const { return test_.music_busy || (mlib_ && mlib_->Busy()) || FolderChanging(); }  // (S113 ANDSTORE review: FolderChanging)

  void StopPreview() {
    ApplyPreview(preview_.OnLeave(), nullptr);
  }
  void ApplyPreview(const musiclib::PreviewState::Act& a, const musiclib::Entry* e) {
    using Do = musiclib::PreviewState::Do;
    if (a.what == Do::kStart && e && e->state == musiclib::State::kReady) {
      preview_player_->Post(++preview_seq_, e->meta.audio);
      preview_seen_ = false, preview_started_ms_ = SDL_GetTicks();
      Log("music: preview %s", e->file.c_str());
    } else if (a.what == Do::kStop) {
      preview_player_->Post(-1, {});
      preview_seen_ = false;
    }
  }

  // ---- album art: the importer's 256x256 PNG as a texture (two a frame, so a long list opens smoothly)
  const Texture* Thumb(const fs::path& png) {
    const std::string key = U8(png);
    auto it = thumbs_.find(key);
    if (it != thumbs_.end()) return it->second.tex ? &it->second : nullptr;
    if (thumb_loads_ >= 2) return nullptr;
    ++thumb_loads_;
    Texture t;
    std::ifstream in(png, std::ios::binary);
    const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    int w = 0, h = 0, n = 0;
    if (!bytes.empty())
      if (unsigned char* px = stbi_load_from_memory(bytes.data(), int(bytes.size()), &w, &h, &n, 4)) {
        t = MakeTexture(renderer_, std::vector<uint8_t>(px, px + size_t(w) * size_t(h) * 4), w, h);
        stbi_image_free(px);
      }
    Texture& slot = thumbs_[key];
    slot = t;
    return slot.tex ? &slot : nullptr;
  }
  // No art: a generic record drawn in code (black disc, grooves, a red label), the PC launcher's.
  void DrawRecord(ImDrawList* dl, ImVec2 a, float size, bool dim) {
    const ImVec2 c(a.x + size / 2, a.y + size / 2);
    const float r = size / 2;
    const int al = dim ? 150 : 255;
    dl->AddRectFilled(a, ImVec2(a.x + size, a.y + size), kMenuBlack);
    dl->AddCircleFilled(c, r * 0.9f, IM_COL32(14, 14, 18, 255), 40);
    for (float g = 0.45f; g < 0.88f; g += 0.12f) dl->AddCircle(c, r * g, IM_COL32(48, 48, 58, 255), 40, 1.0f);
    dl->AddCircleFilled(c, r * 0.30f, IM_COL32(203, 1, 0, al), 24);
    dl->AddCircleFilled(c, r * 0.06f, IM_COL32(20, 20, 24, 255), 12);
  }
  // The play button over a thumbnail: a dark disc with a white triangle; red with a white square while it plays.
  void DrawPlayButton(ImDrawList* dl, ImVec2 c, float r, bool playing, bool held) {
    dl->AddCircleFilled(c, r, playing ? kMenuRed : IM_COL32(0, 0, 0, held ? 235 : 170), 28);
    dl->AddCircle(c, r, IM_COL32(255, 255, 255, 200), 28, D(1.5f));
    if (playing) {
      const float s = r * 0.42f;
      dl->AddRectFilled(ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), IM_COL32_WHITE);
    } else {
      const float s = r * 0.46f;
      dl->AddTriangleFilled(ImVec2(c.x - s * 0.7f, c.y - s * 1.05f), ImVec2(c.x - s * 0.7f, c.y + s * 1.05f), ImVec2(c.x + s * 1.15f, c.y),
                            IM_COL32_WHITE);
    }
  }
  void DrawEqualiser(ImDrawList* dl, ImVec2 a, float w, float h) {
    const double t = double(SDL_GetTicks()) / 1000.0;
    const float bw = w / 5.f;
    for (int i = 0; i < 3; ++i) {
      const float k = 0.3f + 0.7f * float(0.5 + 0.5 * std::sin(t * (5.0 + 2.3 * i) + i * 1.7));
      dl->AddRectFilled(ImVec2(a.x + i * 2 * bw, a.y + h * (1 - k)), ImVec2(a.x + i * 2 * bw + bw, a.y + h), kMenuRed);
    }
  }
  static std::string Dots(uint64_t ms) { return std::string(size_t(1 + (ms / 350) % 3), '.'); }

  // One library song. Tap the picture: play / stop its preview. Tap the rest of the row: its actions (USE THIS SONG, REMOVE).
  void LibraryRow(const musiclib::Entry& e) {
    using musiclib::State;
    ImGui::PushID(e.file.c_str());
    const float h = D(88), thumb = D(68), zone = D(88);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const bool ready = e.state == State::kReady, sel = lib_sel_ == e.file, playing = preview_.playing() == e.file;
    ImGui::SetCursorScreenPos(p);
    const bool can_play = e.previewable();
    const bool play_tap = ImGui::InvisibleButton("##play", ImVec2(zone, h)) && !drag_cancelled_ && can_play;
    const bool play_held = ImGui::IsItemActive() && !drag_cancelled_ && can_play;
    ImGui::SetCursorScreenPos(ImVec2(p.x + zone, p.y));
    const bool body_tap = ImGui::InvisibleButton("##body", ImVec2(std::max(D(40), w - zone), h)) && !drag_cancelled_;
    const bool body_held = ImGui::IsItemActive() && !drag_cancelled_;
    const bool body_focus = ImGui::IsItemFocused();
    // The rule: hovering or focusing a row (pointer, keyboard, pad) NEVER plays anything; only the play button does.
    if (ImGui::IsItemHovered() || body_focus) ApplyPreview(preview_.OnRowFocus(e.file), &e);
    if (play_tap) ApplyPreview(preview_.OnPlayButton(e.file), &e);
    if (body_tap) lib_sel_ = sel ? std::string() : e.file, lib_confirm_ = false;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 bg = body_held ? IM_COL32(60, 8, 11, 255) : kMenuBlack;
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), bg);
    if (e.current && ready) {  // the red parallelogram, as on Row: the song the game plays
      const float sk = D(6), bw = D(8);
      const ImVec2 q[4] = {{p.x, p.y}, {p.x + bw + sk, p.y}, {p.x + bw, p.y + h}, {p.x, p.y + h}};
      dl->AddConvexPolyFilled(q, 4, kMenuRed);
    }
    if (sel || body_focus) dl->AddRect(p, ImVec2(p.x + w, p.y + h), IM_COL32(255, 255, 255, 160), 0, 0, D(1.5f));
    // picture
    const ImVec2 ta(p.x + D(12), p.y + (h - thumb) / 2);
    const Texture* art = e.has_art() ? Thumb(e.meta.thumb) : nullptr;
    if (art) {
      dl->AddImage(art->Ref(), ta, ImVec2(ta.x + thumb, ta.y + thumb));
      if (!ready) dl->AddRectFilled(ta, ImVec2(ta.x + thumb, ta.y + thumb), IM_COL32(0, 0, 0, 130));
    } else DrawRecord(dl, ta, thumb, !ready);
    const ImVec2 tc(ta.x + thumb / 2, ta.y + thumb / 2);
    if (can_play) DrawPlayButton(dl, tc, D(19), playing, play_held);
    else if (e.state == State::kRefused) {  // a red cross: this song cannot be played
      const float s = D(11);
      dl->AddCircleFilled(tc, D(19), IM_COL32(0, 0, 0, 190), 28);
      dl->AddLine(ImVec2(tc.x - s * .6f, tc.y - s * .6f), ImVec2(tc.x + s * .6f, tc.y + s * .6f), IM_COL32(255, 110, 90, 255), D(2.5f));
      dl->AddLine(ImVec2(tc.x - s * .6f, tc.y + s * .6f), ImVec2(tc.x + s * .6f, tc.y - s * .6f), IM_COL32(255, 110, 90, 255), D(2.5f));
    } else {  // converting: a turning arc
      const float a0 = float(SDL_GetTicks() % 1200) / 1200.f * 6.2832f;
      dl->PathArcTo(tc, D(13), a0, a0 + 4.2f, 20);
      dl->PathStroke(IM_COL32(255, 255, 255, 230), 0, D(3));
    }
    // text
    const float tx = p.x + zone + D(12), tw = std::max(D(40), w - zone - D(12) - D(12));
    dl->PushClipRect(ImVec2(tx, p.y), ImVec2(tx + tw, p.y + h), true);
    const float line = ImGui::GetTextLineHeight();
    const ImU32 dim = ImGui::GetColorU32(kDim);
    ImFont* font = ImGui::GetFont();
    const float fs1 = ImGui::GetFontSize();
    float y = p.y + D(11);
    dl->AddText(font, fs1, ImVec2(tx, y), IM_COL32_WHITE, e.title().c_str());
    y += line + D(2);
    if (ready) {
      std::string by = musiclib::ByLine(e.meta);
      by += (by.empty() ? "" : "   ") + musiclib::FormatTime(e.meta.seconds);
      dl->AddText(font, fs1 * 0.86f, ImVec2(tx, y), dim, by.c_str());
      y += line * 0.86f + D(5);
      float x = tx;
      if (e.current && ready) {
        const char* tag = T("CURRENT", "SAAT INI");
        const ImVec2 ts = font->CalcTextSizeA(fs1 * 0.66f, FLT_MAX, 0, tag);
        dl->AddRectFilled(ImVec2(x, y - D(1)), ImVec2(x + ts.x + D(12), y + ts.y + D(3)), kMenuRed);
        dl->AddText(font, fs1 * 0.66f, ImVec2(x + D(6), y + D(1)), IM_COL32_WHITE, tag);
        x += ts.x + D(20);
      }
      const std::string num = musiclib::LoudnessText(e.meta) + "  " + musiclib::GainText(e.meta);
      dl->AddText(font, fs1 * 0.72f, ImVec2(x, y + D(1)), dim, (can_play ? num : std::string(T("plays as it is (no preview)", "diputar apa adanya (tanpa preview)"))).c_str());
    } else if (e.state == State::kConverting) {
      dl->AddText(font, fs1 * 0.86f, ImVec2(tx, y), dim, (std::string(T("converting", "mengonversi")) + Dots(SDL_GetTicks())).c_str());
    } else {
      dl->PopClipRect();  // (a refusal can be a sentence: it wraps instead of being cut)
      dl->PushClipRect(ImVec2(tx, p.y), ImVec2(tx + tw, p.y + h), true);
      dl->AddText(font, fs1 * 0.78f, ImVec2(tx, y), IM_COL32(255, 140, 115, 255), e.meta.err.c_str(), nullptr, tw);
    }
    dl->PopClipRect();
    if (playing) DrawEqualiser(dl, ImVec2(p.x + w - D(30), p.y + h - D(34)), D(18), D(22));
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h));
    ImGui::Dummy(ImVec2(0, D(4)));
    ImGui::PopID();
    if (!sel) return;
    // the row's actions (their own ID scope: the NEW SONGS rows have buttons of the same names)
    ImGui::PushID(e.file.c_str());
    ImGui::PushID("actions");
    const std::string shown = e.title();
    if (ready && Button(T("USE THIS SONG AT MY ENTRANCES", "PAKAI LAGU INI DI ENTRANCE SAYA"), !e.current)) {
      const std::string err = Lib().SetCurrent(e.file);
      Log("music: current song '%s': %s", e.file.c_str(), err.empty() ? "ok" : err.c_str());
      ShowToast(err.empty() ? std::string(T("Entrances now play: ", "Entrance sekarang memainkan: ")) + shown
                            : std::string(T("Not changed: ", "Tidak diubah: ")) + err);
      lib_checked_ = {};
      if (err.empty() && !s_.music) s_.music = true, Save(false);
    }
    if (!lib_confirm_) {
      if (Button(T("REMOVE FROM THE LIBRARY", "HAPUS DARI PUSTAKA"))) lib_confirm_ = true;
    } else {
      Note(T("Remove it? This is the only copy: the original file was moved in when the song was added.",
             "Hapus? Ini satu-satunya salinan: file asli dipindah saat lagu ditambahkan."));
      if (Button(T("YES, REMOVE", "YA, HAPUS"))) {
        ApplyPreview(preview_.OnRemoved(e.file), &e);
        const std::string err = Lib().Remove(e.file);
        Log("music: remove '%s': %s", e.file.c_str(), err.empty() ? "ok" : err.c_str());
        ShowToast(err.empty() ? std::string(T("Removed: ", "Dihapus: ")) + shown : std::string(T("Not removed: ", "Tidak dihapus: ")) + err);
        lib_sel_.clear(), lib_confirm_ = false, lib_checked_ = {};
        RefreshLibrary(true);
      }
      if (Button(T("CANCEL", "BATAL"))) lib_confirm_ = false;
    }
    ImGui::PopID();
    ImGui::PopID();
  }

  // GIVE HIM: the copy of the song to <mods>/music/<id>.<ext> runs on the worker (a song is megabytes), then the theme file is
  // converted with the card (a cache hit for a song that is already converted).
  void GiveTheme(int id, const std::string& who, const fs::path& src, const std::string& what) {
    const fs::path mods = MusicMods();
    std::string ext = U8(src.extension());
    for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
    const bool ind = Ind();
    Lib().Task(
        [mods, id, who, src, what, ind] {
          const std::string err = music::AssignTheme(mods, id, src, ind);
          if (!err.empty()) return musiclib::Message{false, std::string(ind ? "Tidak diberikan: " : "Not given: ") + err};
          return musiclib::Message{true, who + (ind ? " sekarang masuk dengan " : " now enters to ") + what};
        },
        music::MusicDir(mods) / fs::u8path(std::to_string(id) + ext));  // converted afterwards (AssignTheme names the copy <id><ext>)
  }
  void MusicEvent(const platform::Event& e) {
    using E = platform::Event;
    if (e.kind == E::kSongsAdded) {
      // e.b = what the picker was for: "@library" / "@new" (several files, the staging folder), or a character id (one theme file, in place)
      Log("music: file(s) picked (%s): %s", e.b.c_str(), e.a.c_str());
      if (!e.ok) {  // nothing was copied: the reason is the message (full phone, not a song file ...)
        ShowToast(e.a.empty() ? T("No song was added", "Tidak ada lagu yang ditambahkan") : e.a, 6000);
        return;
      }
      musiclib::Library& lib = Lib();
      if (!e.b.empty() && e.b[0] != '@') {  // a wrestler's own theme: the picker put <id>.<ext> in place; the importer checks it
        // lane 297b: the pick waits in the theme staging folder; the library installs it (and drops the earlier theme) only after it converts
        std::error_code sec;
        for (const auto& f : fs::directory_iterator(musiclib::StagingDir(MusicMods(), "theme"), sec))
          if (f.is_regular_file(sec) && musiclib::U8(f.path().stem()) == e.b && audio_import::IsSupportedExt(f.path())) {
            lib.InstallTheme(f.path(), e.b);
            break;
          }
      } else if (e.b == "@new") {
        lib.ImportIncoming(music::NewSongsDir(MusicMods()));
      } else {
        lib.ImportIncoming();
      }
      ShowToast(e.a, 4000);  // "2 song(s) added, 1 not a song file"; the card shows the conversion
      lib_checked_ = {}, songs_checked_ = {};
    } else if (e.kind == E::kTextEntered && e.ok && e.b.rfind("rename:", 0) == 0) {
      const int id = std::atoi(e.b.c_str() + 7);
      const std::string err = music::RenameNewSong(MusicMods(), id, e.a, Ind());
      Log("music: rename %d -> '%s': %s", id, e.a.c_str(), err.empty() ? "ok" : err.c_str());
      if (!err.empty()) ShowToast(std::string(T("Not renamed: ", "Tidak diganti nama: ")) + err, 5000);
      RefreshSongs(true);
    }
  }

  void MusicGroup() {
    RefreshSongs();
    RefreshLibrary();
    musiclib::Library& lib = Lib();
    const fs::path mods = MusicMods();
    GroupTitle(T("MUSIC", "MUSIK"));
    Note(T("Your own songs at the entrances. Keep them in the LIBRARY below; every song is converted to the loudness of the game's own "
           "music. Or give a song to one wrestler further down to replace his own theme.",
           "Lagumu sendiri di entrance. Simpan di PUSTAKA di bawah; setiap lagu dikonversi ke kenyaringan musik game "
           "sendiri. Atau berikan lagu ke satu pegulat di bawah untuk mengganti temanya."));
    if (Toggle(T("USE MY MUSIC", "PAKAI MUSIK SAYA"), s_.music, s_.music ? T("On: your songs are in the game", "Aktif: lagumu ada di game") : T("Off: the game's own music only", "Mati: hanya musik game sendiri"))) Save(false);
    // ---- LIBRARY
    GroupTitle(T("LIBRARY", "PUSTAKA"));
    Note(T("Tap the picture of a song to hear it. Tap the rest of a row to use it at the entrances or remove it. The red-edged song is "
           "the one the game plays.",
           "Ketuk gambar lagu untuk mendengarnya. Ketuk bagian lain baris untuk memakainya di entrance atau menghapusnya. Lagu "
           "berpinggir merah adalah yang dimainkan game."));
    if (Button(T("ADD A SONG", "TAMBAH LAGU"), !TronZipRunning() && !MusicBlocked())) {
      platform::PickAudio(musiclib::StagingDir(mods, "library"), "@library");
    }
    Note(T("MP3, M4A, OGG, OPUS, FLAC, WAV, AAC or WMA. Your copy moves into the app's folder: the original file is removed once the song is added. A file that "
           "is not playable audio is turned away with the reason.",
           "MP3, M4A, OGG, OPUS, FLAC, WAV, AAC atau WMA. Salinanmu pindah ke folder aplikasi: file asli dihapus setelah lagu ditambahkan. File yang "
           "bukan audio yang bisa diputar ditolak beserta alasannya."));
    if (lib_entries_stale_) lib_entries_ = lib.Entries(), lib_entries_stale_ = false;  // S112 LAUNCHOPT: not copied every frame
    const std::vector<musiclib::Entry>& songs = lib_entries_;
    if (lib.Importing() > 0) {
      char b[96];
      std::snprintf(b, sizeof b, T("Adding %d song(s)%s", "Menambahkan %d lagu%s"), lib.Importing(), Dots(SDL_GetTicks()).c_str());
      ImGui::TextColored(kBad, "%s", b);
    }
    for (const musiclib::Entry& e : songs) {
      // (rows far outside the screen are only space: no texture is read for them)
      const float row_h = D(92);
      const ImVec2 cp = ImGui::GetCursorScreenPos();
      if (!ImGui::IsRectVisible(cp, ImVec2(cp.x + 10, cp.y + row_h))) {
        ImGui::Dummy(ImVec2(1, row_h));
        continue;
      }
      LibraryRow(e);
    }
    {
      int ready = 0, bad = 0;
      for (const musiclib::Entry& e : songs) ready += e.state == musiclib::State::kReady, bad += e.state == musiclib::State::kRefused;
      char head[160];
      if (songs.empty()) std::snprintf(head, sizeof head, "%s", T("No songs yet: ADD A SONG.", "Belum ada lagu: TAMBAH LAGU."));
      else std::snprintf(head, sizeof head, T("%d song(s) in the library%s.", "%d lagu di pustaka%s."), int(songs.size()), bad ? T(", some cannot be played (remove them)", ", beberapa tidak bisa diputar (hapus)") : "");
      (void)ready;
      Note(head);
    }
    // ---- NEW SONGS (the game's MUSIC list)
    GroupTitle(T("NEW SONGS IN THE MUSIC LIST", "LAGU BARU DI DAFTAR MUSIK"));
    Note(T("Extra entries at the end of Create-an-Entrance's MUSIC list (the game's own menu is the picker). A wrestler keeps the one you "
           "gave him.",
           "Entri tambahan di akhir daftar MUSIK Create-an-Entrance (menu game sendiri yang jadi pemilihnya). Pegulat menyimpan lagu yang "
           "kamu berikan."));
    if (Button(T("ADD SONGS", "TAMBAH LAGU"), !TronZipRunning() && !MusicBlocked())) {
      platform::PickAudio(musiclib::StagingDir(mods, "new"), "@new");
    }
    // ---- NEW SONGS
    int shown = 0, waiting = 0;
    for (size_t i = 0; i < songs_.size(); ++i) {
      const music::NewSong& sg = songs_[i];
      if (!sg.present) continue;
      ++shown;
      const bool ready = songs_ready_[i] != 0;
      waiting += ready ? 0 : 1;
      char note[160];
      std::snprintf(note, sizeof note, "%s  -  id %d  -  %s", sg.file.c_str(), sg.id, ready ? T("ready", "siap") : T("waiting to be converted", "menunggu dikonversi"));
      ImGui::PushID(sg.id);
      if (Choice(sg.name.c_str(), song_sel_ == sg.id, note)) song_sel_ = song_sel_ == sg.id ? -1 : sg.id, song_confirm_ = false;
      ImGui::PopID();
      if (song_sel_ == sg.id) {
        ImGui::PushID(sg.id);
        ImGui::PushID("newsong");
        if (Button(T("RENAME", "GANTI NAMA"))) platform::PromptText(T("Name in the game's MUSIC list", "Nama di daftar MUSIK game"), sg.name, "rename:" + std::to_string(sg.id));
        if (!song_confirm_) {
          if (Button(T("REMOVE THIS SONG", "HAPUS LAGU INI"))) song_confirm_ = true;
        } else {
          Note(T("Remove it? A wrestler who has it will have no entrance music until you pick another.",
               "Hapus? Pegulat yang memakainya tidak punya musik entrance sampai kamu memilih yang lain."));
          if (Button(T("YES, REMOVE", "YA, HAPUS"))) {
            const std::string err = music::RemoveNewSong(mods, sg.file, Ind());
            Log("music: remove '%s': %s", sg.file.c_str(), err.empty() ? "ok" : err.c_str());
            ShowToast(err.empty() ? std::string(T("Removed: ", "Dihapus: ")) + sg.file : std::string(T("Not removed: ", "Tidak dihapus: ")) + err);
            song_sel_ = -1, song_confirm_ = false;
            RefreshSongs(true);
            ImGui::PopID();
            ImGui::PopID();
            break;  // (the list changed under the loop)
          }
          if (Button(T("CANCEL", "BATAL"))) song_confirm_ = false;
        }
        ImGui::PopID();
        ImGui::PopID();
      }
    }
    char head[128];
    std::snprintf(head, sizeof head, shown ? T("%d new song(s).", "%d lagu baru.") : T("No new songs yet: ADD SONGS.", "Belum ada lagu baru: TAMBAH LAGU."), shown);
    Note(head);
    if (waiting) Note(T("A song marked \"waiting to be converted\" is converted by this launcher (the bar at the bottom); the game never converts.",
                            "Lagu yang ditandai \"menunggu dikonversi\" dikonversi oleh launcher ini (bar di bawah); game tidak pernah mengonversi."));
    // ---- WRESTLERS' THEMES
    GroupTitle(T("WRESTLERS' THEMES", "TEMA PEGULAT"));
    Note(T("Replace one wrestler's own theme: yours plays at his entrance instead. Needs USE MY MUSIC on.",
           "Ganti tema milik satu pegulat: lagumu diputar di entrance-nya. Butuh PAKAI MUSIK SAYA aktif."));
    if (Button(themes_open_ ? T("HIDE THE WRESTLERS", "SEMBUNYIKAN PEGULAT") : T("SHOW THE WRESTLERS", "TAMPILKAN PEGULAT"))) themes_open_ = !themes_open_;
    if (!themes_open_) return;
    for (const assets::IdName& c : assets::kCharacterNames) {
      if (!*c.name) continue;
      const fs::path th = ThemeOf(mods, c.id);  // S112 LAUNCHOPT: looked up once (it stat'ed up to 10 names for every wrestler every frame)
      const std::string note = th.empty() ? std::string(T("original theme", "tema asli")) : std::string(T("yours: ", "milikmu: ")) + U8(th.filename());
      ImGui::PushID(c.id);
      if (Choice(c.name, theme_sel_ == c.id, note.c_str())) theme_sel_ = theme_sel_ == c.id ? -1 : c.id;
      ImGui::PopID();
      if (theme_sel_ != c.id) continue;
      // a song from the LIBRARY, else one of the NEW SONGS
      for (const musiclib::Entry& e : songs) {
        if (e.state != musiclib::State::kReady) continue;
        ImGui::PushID(e.file.c_str());
        if (Choice((std::string(T("GIVE HIM  ", "BERIKAN  ")) + e.title()).c_str(), false)) {
          GiveTheme(c.id, c.name, e.path, e.title());
        }
        ImGui::PopID();
      }
      for (const music::NewSong& sg : songs_) {
        if (!sg.present) continue;
        ImGui::PushID(sg.id);
        if (Choice((std::string(T("GIVE HIM  ", "BERIKAN  ")) + sg.name).c_str(), false)) {
          GiveTheme(c.id, c.name, music::NewSongsDir(mods) / fs::u8path(sg.file), sg.name);
        }
        ImGui::PopID();
      }
      if (Button(T("PICK A FILE...", "PILIH FILE..."), !MusicBlocked())) {
        platform::PickAudio(musiclib::StagingDir(mods, "theme"), std::to_string(c.id));
      }
      if (Button(T("ORIGINAL MUSIC", "MUSIK ASLI"), !th.empty())) {
        music::RevertTheme(mods, c.id);
        theme_of_.erase(c.id);  // (S112 LAUNCHOPT: looked up again)
        Log("music: theme of %d back to the original", c.id);
        ShowToast(std::string(c.name) + T(": the original theme", ": tema asli"));
      }
    }
  }
  void StartViewer(const std::vector<std::string>& more = {}) {
    if (TronsBlock(more.empty() ? "The Arena Viewer" : "The Superstar Importer",
               more.empty() ? "Arena Viewer" : "Superstar Importer")) return;  // Session 98
    if (FolderBlock(more.empty() ? "The Arena Viewer" : "The Superstar Importer",
                more.empty() ? "Arena Viewer" : "Superstar Importer")) return;  // S113 ANDSTORE
    StopPreview();  // lane 297: a song heard in the library does not play on into the viewer
    std::vector<std::string> args = {"--game", address_.rfind("content://", 0) == 0 ? std::string(kGameFdToken) : read_path_};
    for (const std::string& m : more) args.push_back(m);
    // S113 ANDSTORE review: the mods folder in use goes to the Arena Viewer too (its tron replacements and lighting saves are the player's
    // mods): without --mods the phone's viewer made and used <app>/mods (viewer_main.cpp main), not the folder the files moved to. Made
    // here as the viewer made its own, so the viewer's mods switch starts on.
    std::error_code mec;
    fs::create_directories(uf_.root / "mods", mec);
    args.push_back("--mods"), args.push_back(ModsDir());
    if (!more.empty()) {  // Session 98 (Superstar Importer): its pack in the mods folder, its switch in this launcher's settings file
      Save();
      args.push_back("--settings-file"), args.push_back(U8(SettingsPath()));
    }
    std::error_code ec;
    if (!s_.dlc) args.push_back("--no-dlc");
    else if (fs::is_directory(DlcDir(), ec)) {
      args.push_back("--dlc"), args.push_back(U8(DlcDir()));
      const std::string off = JoinIds(ParseIds(s_.dlc_off));
      if (!off.empty()) args.push_back("--dlc-off"), args.push_back(off);
    }
    std::string line;
    for (const auto& a : args) line += " " + a;
    Log("ARENA VIEWER:%s", line.c_str());
    platform::StartViewer(args, address_);
  }

  void Wm30Page() {
    if (!game_ok_) {
      Note(T("Choose your game files first: the list comes from them.", "Pilih file game kamu dulu: daftarnya berasal dari sana."));
      return;
    }
    EnsureWm30();  // the list, read once (the LIBRARY card shares it)
    if (!wm30_.ok) {
      ImGui::TextColored(kBad, T("The list could not be read: %s", "Daftar tidak bisa dibaca: %s"), wm30_.error.c_str());
      return;
    }
    Note(T("Pick a match, then PLAY THIS MATCH: the game goes straight to it.",
               "Pilih match, lalu MAINKAN MATCH INI: game langsung masuk ke match itu."));
    int era = -1;
    for (size_t i = 0; i < wm30_.matches.size(); ++i) {
      const auto& m = wm30_.matches[i];
      if (m.era != era) {
        era = m.era;
        GroupTitle(m.era >= 0 && m.era < 5 && !wm30_.era_names[m.era].empty() ? wm30_.era_names[m.era].c_str() : T("ERA", "ERA"));
      }
      ImVec2 p;
      ImGui::PushID(int(i));
      const float h = D(70);
      if (Row("##m", h, wm30_pick_ == int(i), &p)) wm30_pick_ = int(i);
      ImGui::PopID();
      ImDrawList* dl = ImGui::GetWindowDrawList();
      const float line = ImGui::GetTextLineHeight();
      const std::pair<std::string, std::string>& txt = wm30_lines_[i];  // (Wm30Lines: made from these matches when they were read)
      ImGui::PushClipRect(p, ImVec2(p.x + ImGui::GetContentRegionAvail().x - D(8), p.y + h), true);
      dl->AddText(ImVec2(p.x + D(18), p.y + h / 2 - line - D(1)), IM_COL32_WHITE, txt.first.c_str());
      dl->AddText(ImVec2(p.x + D(18), p.y + h / 2 + D(1)), ImGui::GetColorU32(kDim), txt.second.c_str());
      ImGui::PopClipRect();
    }
  }
  void Wm30Bar(ImVec2 pos, float w) {
    const bool picked = wm30_pick_ >= 0 && wm30_pick_ < int(wm30_.matches.size());
    if (SlantButton(picked ? T("PLAY THIS MATCH", "MAINKAN MATCH INI") : T("PICK A MATCH", "PILIH MATCH"), ImVec2(pos.x + D(8), pos.y + D(10)),
                    ImVec2(w - D(16), D(70)), picked && game_ok_ && !TronZipRunning(), D(36)) && picked)
      Play(wm30_.matches[size_t(wm30_pick_)].index);
  }

  // The save folder's size, counted when the page opens and after an import (Session 72: it was counted every frame).
  void ScanSaves() {
    ScanSnapshots();  // S112 LAUNCHOPT: SNAPSHOTS BEFORE PLAY, read here (it was read every frame)
    std::error_code ec;
    save_exists_ = fs::is_directory(SaveDir(), ec);
    save_bytes_ = 0, save_files_ = 0;
    if (!save_exists_) return;
    for (const auto& e : fs::recursive_directory_iterator(SaveDir(), ec))
      if (e.is_regular_file(ec) && U8(e.path()).find("/cache") == std::string::npos)
        save_bytes_ += e.file_size(ec), ++save_files_;
  }

  // ---------------------------------------------------------------- S113 ANDSTORE: where the player's files are (UserFolder.java decides)
  void UserFolderGroup() {
    GroupTitle(T("WHERE YOUR FILES ARE", "DI MANA FILE KAMU"));
    const std::string& st = uf_.state;
    const std::string where = U8(uf_.root);
    if (st == "shared")
      Note((std::string(T("Your saves, mods, DLC, game folder and photos are in ", "Save, mod, DLC, folder game dan fotomu ada di ")) + where +
            T(". A file manager or a PC can reach them there, and they stay when the app is uninstalled. "
              "All logs are in the logs/ subfolder there.",
              ". File manager atau PC bisa menjangkaunya di sana, dan file tetap ada saat aplikasi di-uninstall. "
              "Semua log ada di subfolder logs/ di sana.")).c_str());
    else if (st == "lost")
      Note((std::string(T("Your files are set to ", "File kamu diatur ke ")) + where +
            T(", but the app cannot reach it now (the folder or its card is gone, or All files access "
              "was turned off). Put it back, or choose again below. PLAY waits until then.",
              ", tapi aplikasi tidak bisa menjangkaunya sekarang (folder atau kartunya hilang, atau akses Semua file "
              "dimatikan). Kembalikan, atau pilih lagi di bawah. MAIN menunggu sampai saat itu.")).c_str());
    else if (st == "moving")
      Note(T("Your files are being moved. PLAY works again when that is done.",
             "File kamu sedang dipindah. MAIN bisa dipakai lagi setelah selesai."));
    else
      Note(T("Your saves, mods, DLC, game folder and photos are in the game folder, next to the game files. All logs are in the game "
             "folder's logs/ subfolder, so they are easy to find for a bug report.",
             "Save, mod, DLC, folder game dan fotomu ada di folder game, di samping file game. Semua log ada di subfolder logs/ di "
             "folder game, supaya mudah ditemukan untuk laporan bug."));
    if (st == "unasked")
      Note(T("Pick your game files first: your saves, mods, DLC and photos live in the game folder, next to the game files. All logs live "
             "in the game folder's logs/ subfolder.",
             "Pilih file game kamu dulu: save, mod, DLC dan fotomu tinggal di folder game, di samping file game. Semua log tinggal di "
             "subfolder logs/ di folder game."));
    const bool can = !folder_busy_ && st != "moving";
    // The game folder is the files' home now: the button moves the files back there (a no-op when they are already
    // there), and it only works once game files are known.
    if (Button(T("USE GAME FOLDER", "PAKAI FOLDER GAME"), can && game_ok_)) ChangeFolder("default");
    if (Button(T("CHOOSE A FOLDER...", "PILIH FOLDER..."), can)) ChangeFolder("pick");
    Note(T("A chosen folder gets a WWE 2K14 folder of its own inside it, unless it is the game folder, which is the home itself. Nothing else in it is touched.",
           "Folder yang dipilih mendapat folder WWE 2K14 sendiri di dalamnya, kecuali kalau itu folder game, yang memang jadi rumahnya. Tidak ada yang lain di dalamnya yang disentuh."));  // (S113 review: UserFolder.rootFor)
  }
  void ChangeFolder(const char* how) {
    if (TronsBlock("Moving your files", "Memindahkan file kamu")) return;
    if (platform::GameAlive()) return ShowToast(T("The game is still running: close it, then move your files.", "Game masih berjalan: tutup dulu, lalu pindahkan file kamu."), 6000);
    StopPreview();
    if (stars_job_ || (mlib_ && mlib_->Pending() > 0))
      return ShowToast(T("Your superstars or songs are being prepared: move your files when that is done.",
                             "Superstar atau lagumu sedang disiapkan: pindahkan file kamu setelah selesai."), 6000);
    folder_busy_ = true;
    Log("user folder: change (%s) from %s %s", how, uf_.state.c_str(), U8(uf_.root).c_str());
    platform::ChangeUserFolder(how);
  }
  // (review) A change asked for and not answered, or a move not finished: the buttons that copy into the player's folder (ADD DLC FILES,
  // IMPORT SAVE, the song picks) stay off, since their folder is named now and the copy would land in the old place.
  bool FolderChanging() const { return folder_busy_ || uf_.state == "moving"; }
  // PLAY and the viewer wait while the folder is changing or out of reach (a game there would start a second save), and while no
  // folder has been chosen yet (there is no writable folder to play on).
  bool FolderBlock(const char* what, const char* what_id) {
    if (!folder_busy_ && uf_.state != "moving" && uf_.state != "lost" && uf_.state != "unasked") return false;
    Log("%s refused: the files folder is %s", what, folder_busy_ ? "changing" : uf_.state.c_str());
    GoPage(kSaves);
    ShowToast(std::string(Ind() ? what_id : what) +
                  (uf_.state == "lost"
                       ? T(" needs your files folder, which can't be reached now: see WHERE YOUR FILES ARE.",
                           " butuh folder file kamu, yang tidak bisa dijangkau sekarang: lihat DI MANA FILE KAMU.")
                       : uf_.state == "unasked"
                             ? T(" needs your files folder chosen first: see WHERE YOUR FILES ARE.",
                                 " butuh folder file kamu dipilih dulu: lihat DI MANA FILE KAMU.")
                             : T(" waits until your files are moved.", " menunggu sampai file kamu selesai dipindah.")),
              8000);
    return true;
  }
  // After a change (kUserFolder): every path follows the new root in this same session. files_ and logs_
  // are asked fresh (platform::FilesDir/LogsDir read Java's answer again, never a start-up cache), the
  // launcher log is reopened in the new logs/ (the move carried logs/ with it; the old stream would keep
  // writing to the moved or deleted inode), and every cached read of the old root is redone: the settings
  // (the canonical file at the new root, which the move's newer-wins merge settled), the ladder's rung,
  // history and advice, the last run, the touch layout, the log view, the song library, the mods, the
  // game files, the DLC and the saves with their snapshots. All derived paths (SettingsPath, TronsDir,
  // SnapRoot, the precompile/diag/driver markers, HistoryPath, RungPath and the rest) are functions of
  // files_/logs_/uf_, so refreshing those three is what moves them.
  void ReloadUserFolder() {
    uf_ = platform::GetUserFolder();
    files_ = platform::FilesDir();
    if (files_.empty()) files_ = uf_.root;
    logs_ = platform::LogsDir();
    if (logs_.empty()) logs_ = files_ / "logs";
    std::error_code ec;
    fs::create_directories(logs_, ec);
    {
      std::lock_guard<std::mutex> lk(log_mu_);
      log_.close();
      log_.clear();
      log_.open(logs_ / "launcher.log", std::ios::app);
    }
    Log("user folder: %s %s (saves %s, files %s, logs %s)", uf_.state.c_str(), U8(uf_.root).c_str(),
        U8(uf_.saves).c_str(), U8(files_).c_str(), U8(logs_).c_str());
    s_ = LoadSettings(SettingsPath());
    if (!s_.resolution_note.empty()) Log("settings: %s", s_.resolution_note.c_str());
    ScanDrivers();
    CheckDriver();  // the new root's choice, checked (and said out loud) like at start, never dropped silently at PLAY
    stars_key_time_ = {};
    SyncSuperstarsKey(true);
    StopPreview();
    mlib_.reset();  // (its worker keeps its own share of the state and ends by itself: musiclib::Library's destructor)
    lib_started_ = false, check_queued_.clear(), songs_checked_ = {}, lib_checked_ = {};
    stars_sig_.clear(), stars_fit_key_.clear();
    mods_summary_checked_ = {};
    dlc_scanned_ = false;
    ModsReadAgain();  // S112 LAUNCHOPT: the logo save, the themes and the tron count follow the new folder too
    RefreshGame();
    rung_ = ladder::ReadRung(RungPath(), kVersion, s_.driver);
    settings_hash_ = SettingsHash();
    advice_ = ladder::Decide(ladder::ReadHistory(HistoryPath()), kVersion, s_.driver, settings_hash_, rung_.rung);
    last_run_ = check::LastRun(logs_, -1, Ind());
    ReadTouchLayout();
    log_view_.clear();
    if (log_view_on_) ReadLauncherLog();
    ScanDlc();
    ScanSaves();
  }

  void SavesPage() {
    UserFolderGroup();  // S113 ANDSTORE: where the player's files are, and the change
    GroupTitle(T("YOUR SAVE", "SAVE KAMU"));
    if (save_exists_) ImGui::Text(T("%d files, %.1f MB", "%d file, %.1f MB"), save_files_, double(save_bytes_) / (1024.0 * 1024.0));
    else Note(T("No save yet (the game makes one the first time it saves).", "Belum ada save (game membuatnya saat pertama kali menyimpan)."));
    ImGui::Dummy(ImVec2(0, D(6)));
    if (Button(T("EXPORT SAVE (.ZIP)", "EKSPOR SAVE (.ZIP)"), save_exists_)) platform::ExportSaves(SaveDir());
    if (Button(T("IMPORT SAVE (.ZIP)", "IMPOR SAVE (.ZIP)"), !FolderChanging())) platform::ImportSaves(SaveDir());  // (S113 ANDSTORE review: as ADD DLC FILES)
    Note(T("Import replaces the current save; the old one is kept next to it as a backup (the newest two imports).",
           "Impor mengganti save saat ini; yang lama disimpan di sebelahnya sebagai cadangan (dua impor terbaru)."));
    // Session 95 (LADDER): the launcher keeps the last two states of the save it saw before a PLAY.
    GroupTitle(T("SNAPSHOTS BEFORE PLAY", "SNAPSHOT SEBELUM MAIN"));
    bool any = false;
    for (int slot = 0; slot < 2; ++slot) {
      if (!snap_have_[slot]) continue;  // S112 LAUNCHOPT: ScanSnapshots (page open, import, restore, folder change, a new snapshot)
      any = true;
      const std::string label = std::string(T("RESTORE SNAPSHOT ", "PULIHKAN SNAPSHOT ")) + std::to_string(slot + 1) + " (" + snap_time_[slot] + ")";
      if (restore_confirm_ == slot) {
        if (Button((std::string(T("TAP AGAIN TO RESTORE SNAPSHOT ", "KETUK LAGI UNTUK MEMULIHKAN SNAPSHOT ")) + std::to_string(slot + 1)).c_str())) RestoreSnapshot(slot);
        if (Button(T("CANCEL", "BATAL"))) restore_confirm_ = -1;
      } else if (Button(label.c_str())) {
        restore_confirm_ = slot;
      }
    }
    if (!any) Note(T("None yet: a copy of the save is kept each time you press PLAY and it has changed (two copies, at most 64 MB).",
                    "Belum ada: salinan save disimpan setiap kali kamu menekan MAIN dan save berubah (dua salinan, maksimal 64 MB)."));
    else Note((std::string(T("A restore keeps the current save next to it as ", "Pemulihan menyimpan save saat ini di sebelahnya sebagai ")) + U8(SaveDir().filename()) +
               T(".before_restore (the newest two restores; save_backups.txt lists every backup).",
                 ".before_restore (dua pemulihan terbaru; save_backups.txt mencatat semua cadangan)."))
                  .c_str());
  }

  // ---------------------------------------------------------------- Session 95 (LADDER): save snapshots
  fs::path SnapRoot() const { return files_ / "save_snapshots"; }
  fs::path SnapDir(int slot) const { return SnapRoot() / ("snap" + std::to_string(slot)); }
  // A path inside the save that is one of the game's caches (save_backups.h: cache/ and
  // cache_partition/ at the top of the save, never a player's folder that merely contains
  // "cache" in its name): left out of snapshots, carried over by a restore.
  bool InSaveCache(const fs::path& path) const {
    std::error_code ec;
    const fs::path rel = fs::relative(path, SaveDir(), ec);
    if (ec || rel.empty()) return false;
    const std::string first = rel.begin()->string();
    return first == "cache" || first == "cache_partition";
  }
  // Count, bytes and newest modification time of the save (the caches left out), as one line.
  std::string SaveSignature(unsigned long long* bytes = nullptr) const {
    std::error_code ec;
    unsigned long long total = 0, newest = 0, count = 0;
    for (const auto& e : fs::recursive_directory_iterator(SaveDir(), ec)) {
      if (!e.is_regular_file(ec) || InSaveCache(e.path())) continue;
      total += e.file_size(ec), ++count;
      newest = std::max<unsigned long long>(newest, (unsigned long long)e.last_write_time(ec).time_since_epoch().count());
    }
    if (bytes) *bytes = total;
    return std::to_string(count) + " " + std::to_string(total) + " " + std::to_string(newest);
  }
  std::string SnapTime(int slot) const {
    std::ifstream f(SnapRoot() / "state.txt");
    std::string l0, l1, l2, l3;
    std::getline(f, l0), std::getline(f, l1), std::getline(f, l2), std::getline(f, l3);
    const std::string& t = slot == 0 ? l2 : l3;
    return t.empty() ? std::string(T("saved earlier", "disimpan sebelumnya")) : t;
  }
  void SnapshotSaves() {
    std::error_code ec;
    if (!fs::is_directory(SaveDir(), ec)) return;
    unsigned long long bytes = 0;
    const std::string sig = SaveSignature(&bytes);
    std::ifstream in(SnapRoot() / "state.txt");
    std::string last_sig, next, t0, t1;
    std::getline(in, last_sig), std::getline(in, next), std::getline(in, t0), std::getline(in, t1);
    in.close();
    if (sig == last_sig) return;  // unchanged since the last snapshot
    if (bytes > 64ull * 1024 * 1024) {
      Log("saves: %.0f MB is over the 64 MB snapshot cap: no snapshot", double(bytes) / (1024.0 * 1024.0));
      return;
    }
    const int slot = next == "1" ? 1 : 0;
    // Copied beside the slot first and moved into place only when every copy worked: a full phone must not turn a good snapshot
    // into a truncated one.
    const fs::path tmp = SnapRoot() / ("snap" + std::to_string(slot) + ".tmp");
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp, ec);
    bool copy_ok = !ec;
    for (const auto& e : fs::recursive_directory_iterator(SaveDir(), ec)) {
      if (!copy_ok) break;
      if (InSaveCache(e.path())) continue;
      std::error_code cec;
      const fs::path rel = fs::relative(e.path(), SaveDir(), cec);
      if (e.is_directory(cec)) fs::create_directories(tmp / rel, cec);
      else if (e.is_regular_file(cec)) fs::copy_file(e.path(), tmp / rel, fs::copy_options::overwrite_existing, cec);
      if (cec) copy_ok = false;
    }
    if (!copy_ok || ec) {
      Log("saves: snapshot copy failed (%s): the earlier snapshot is kept", ec ? ec.message().c_str() : "a file would not copy");
      fs::remove_all(tmp, ec);
      return;
    }
    fs::remove_all(SnapDir(slot), ec);
    fs::rename(tmp, SnapDir(slot), ec);
    if (ec) {
      Log("saves: snapshot could not be put in place: %s", ec.message().c_str());
      fs::remove_all(tmp, ec);
      return;
    }
    char stamp[32] = "";
    const std::time_t now = std::time(nullptr);
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M", std::localtime(&now));
    (slot == 0 ? t0 : t1) = stamp;
    std::ofstream(SnapRoot() / "state.txt", std::ios::trunc) << sig << "\n" << (slot == 0 ? 1 : 0) << "\n" << t0 << "\n" << t1 << "\n";
    save_backups::Journal(SaveDir().parent_path(), "kept", "save_snapshots/snap" + std::to_string(slot));  // S170
    Log("saves: snapshot %d kept (%.1f MB)", slot + 1, double(bytes) / (1024.0 * 1024.0));
    ScanSnapshots();  // (S112 LAUNCHOPT)
  }
  void RestoreSnapshot(int slot) {
    std::error_code ec;
    if (!fs::is_directory(SnapDir(slot), ec)) return;
    // The current save is set aside under the one backup rule (save_backups.h): the newest two
    // restores are kept, the oldest of that kind goes only now, and every step is journaled.
    const bool had_save = fs::is_directory(SaveDir(), ec);
    const fs::path before = save_backups::SetAside(SaveDir(), ".before_restore");
    if (had_save && before.empty()) {
      ShowToast(T("Could not set the current save aside: nothing restored", "Tidak bisa menyisihkan save saat ini: tidak ada yang dipulihkan"), 8000);
      return;
    }
    fs::create_directories(SaveDir(), ec);
    fs::copy(SnapDir(slot), SaveDir(), fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    // The shader caches stay with the game, not the save (snapshots leave them out): bring them back, as SaveZip does for an import.
    // Without them the launcher would think the precompile is done while the store is gone.
    std::error_code rec;
    if (!before.empty())
      for (const char* keep : {"cache", "cache_partition"})
        if (fs::is_directory(before / keep, rec) && !fs::exists(SaveDir() / keep, rec)) fs::rename(before / keep, SaveDir() / keep, rec);
    Log("saves: snapshot %d restored (%s)", slot + 1, ec ? ec.message().c_str() : "ok");
    ShowToast(ec ? std::string(T("Restore failed: the old save is in ", "Pemulihan gagal: save lama ada di ")) + U8(before)
                  : std::string(T("Snapshot restored", "Snapshot dipulihkan")), 6000);
    restore_confirm_ = -1;
    ScanSaves();
  }
  int restore_confirm_ = -1;  // the slot whose RESTORE was pressed once (the second press does it)

  void HelpPage() {
    GroupTitle(T("PROBLEM REPORTS", "LAPORAN MASALAH"));
    // Session 73: how the last game run ended, and the phone check.
    if (!last_run_.empty()) {
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.55f, 0.45f, 1.0f));
      ImGui::TextWrapped("%s", last_run_.c_str());
      ImGui::PopStyleColor();
    }
    if (Button(T("SHARE THE LAST GAME LOG", "BAGIKAN LOG GAME TERAKHIR"))) ShareLogs();
    Note(T("Sends one .zip through Android's share menu (Discord, email...): a short report, the newest game log, its "
           "start-up record, the launcher's log and settings and this phone's check.",
           "Mengirim satu .zip lewat menu share Android (Discord, email...): laporan singkat, log game terbaru, "
           "catatan start-up-nya, log dan pengaturan launcher, serta hasil pemeriksaan HP ini."));
    // Generals' in-app log viewer: the launcher's own log, on the screen, newest at the bottom (the game log
    // still goes in the report zip above). No Clear: a log the player deleted by accident cannot be re-read.
    if (Button(log_view_on_ ? T("HIDE THE LAUNCHER LOG", "SEMBUNYIKAN LOG LAUNCHER") : T("VIEW THE LAUNCHER LOG", "LIHAT LOG LAUNCHER"))) {
      log_view_on_ = !log_view_on_;
      if (log_view_on_) ReadLauncherLog();
    }
    if (log_view_on_) {
      ImGui::BeginChild("##logview", ImVec2(0, D(260)), ImGuiChildFlags_Borders);
      // The log viewer scrolls by finger on its own: the page's TouchScroll never claims a drag that started here, and this box
      // never claims one the page (or the notes box) is already dragging.
      drag_cancelled_ |= kinetic::FingerScroll(log_scroll_, D(1), false, !scroll_.dragging && !notes_scroll_.dragging);
      ImGui::TextWrapped("%s", log_view_.empty() ? T("The launcher log is empty.", "Log launcher kosong.") : log_view_.c_str());
      ImGui::EndChild();
      Note(T("The launcher's own log, newest at the bottom. The game log goes in the report zip above.",
                 "Log launcher sendiri, yang terbaru di bawah. Log game masuk ke zip laporan di atas."));
    }
    SafeModeHelpUi();  // Session 95 (LADDER)
    DiagHelpUi();  // Session 95: DIAGNOSTIC RUN, above CHECK THIS PHONE
    if (Button(T("CHECK THIS PHONE", "PERIKSA HP INI"))) RunCheck();
    for (const auto& line : check_) {
      static const ImVec4 kColors[3] = {ImVec4(1, 1, 1, 1), ImVec4(0.94f, 0.63f, 0.0f, 1.0f),
                                        ImVec4(0.91f, 0.0f, 0.0f, 1.0f)};  // OK white, warn gold, fail red: the game's own colours
      static const char* const kMarks[3] = {"OK", "!", "X"};
      ImGui::PushStyleColor(ImGuiCol_Text, kColors[std::clamp(line.level, 0, 2)]);
      ImGui::TextWrapped("%s  %s", kMarks[std::clamp(line.level, 0, 2)], line.text.c_str());
      ImGui::PopStyleColor();
    }
    if (check_.empty()) {
      Note(T("Tests what stops the game before its first picture: the game files, storage, memory, the game's memory "
             "block and the phone's Vulkan driver.",
             "Menguji apa yang menghentikan game sebelum gambar pertamanya: file game, penyimpanan, memori, blok "
             "memori game, dan driver Vulkan HP."));
    }
    // Session 80 (Jarrod: "a little fps/frametime/temperature graph ... the toggle in the logging settings"; "light and
    // verbose").
    GroupTitle(T("PERFORMANCE OVERLAY", "OVERLAY PERFORMA"));
    static constexpr const char* kOverlay[] = {"OFF", "LIGHT (just the numbers)", "VERBOSE (with a frame-time graph)"};
    static constexpr const char* kOverlayId[] = {"MATI", "RINGAN (angka saja)", "DETAIL (dengan grafik frame-time)"};
    for (int i = 0; i < 3; ++i)
      if (Choice(T(kOverlay[i], kOverlayId[i]), s_.perf_overlay == i)) s_.perf_overlay = i, Save();
    Note(T("A bar over the game while you play: the renderer and driver, the CPU and RAM, the power, the "
           "temperatures, the frame rate and the frame time. VERBOSE adds the frame-time graph.",
           "Bar di atas game saat kamu bermain: renderer dan driver, CPU dan RAM, daya, suhu, frame rate dan "
           "frame time. VERBOSE menambahkan grafik frame-time."));
    // One toggle per meter (the saved selection: OFF shows none of them, LIGHT/VERBOSE shows the ones on).
    // The bits are gfx_settings.h kPerfMeter*, mirrored (the launcher cannot include the game's header).
    static constexpr int kFps = 1, kFrameMs = 2, kGpuDriver = 4, kGpuMs = 8, kCpu = 16, kRam = 32, kPower = 64,
                         kCpuTemp = 128, kBatteryTemp = 256;
    auto meter = [&](const char* label, int bit, const char* note = nullptr) {
      bool on = (s_.perf_meters & bit) != 0;
      if (Toggle(label, on, note)) {
        s_.perf_meters = on ? (s_.perf_meters | bit) : (s_.perf_meters & ~bit);
        Save();
      }
    };
    meter(T("FPS", "FPS"), kFps);
    meter(T("Frame time", "Waktu frame"), kFrameMs);
    meter(T("GPU / driver", "GPU / driver"), kGpuDriver, T("Vulkan and the driver this run uses", "Vulkan dan driver yang dipakai run ini"));
    meter(T("GPU time", "Waktu GPU"), kGpuMs, T("The GPU's own frame cost, from the renderer's timestamps", "Biaya frame GPU sendiri, dari timestamp renderer"));
    meter(T("CPU", "CPU"), kCpu);
    meter(T("RAM", "RAM"), kRam);
    meter(T("Power", "Daya"), kPower);
    meter(T("CPU temperature", "Suhu CPU"), kCpuTemp);
    meter(T("Battery temperature", "Suhu baterai"), kBatteryTemp);
    Note(T("A meter the phone will not report shows \"--\" instead of a made-up number.",
           "Meter yang tidak bisa dilaporkan HP tampil \"--\", bukan angka karangan."));
    if (Toggle(T("Pin the bar", "Kunci bar"), s_.perf_pinned,
               T("Pinned: the bar stays put and never takes a touch. Unpinned: drag it anywhere.",
                 "Dikunci: bar diam dan tidak menerima sentuhan. Tidak dikunci: seret ke mana saja.")))
      Save();
    GroupTitle(T("UPDATES", "UPDATE"));
    if (Toggle(T("Check for updates", "Periksa update"), s_.check_updates, T("Asks GitHub when the app opens", "Bertanya ke GitHub saat aplikasi dibuka"))) {
      Save();
      if (s_.check_updates) CheckUpdate();
    }
    switch (update_.state) {
      case launcher::UpdateInfo::kChecking: Note(T("Checking...", "Memeriksa...")); break;
      case launcher::UpdateInfo::kLatest: ImGui::TextColored(kGood, "%s", T("No newer release", "Tidak ada rilis yang lebih baru")); break;
      case launcher::UpdateInfo::kFailed: ImGui::TextColored(kBad, T("Update check failed: %s", "Pemeriksaan update gagal: %s"), update_.error.c_str()); break;
      case launcher::UpdateInfo::kAvailable:
        // Session 81: the app installs its own updates: download, SHA-256 check, then Android's own install screen.
        ImGui::TextColored(kGood, T("New release: %s", "Rilis baru: %s"), (update_.name.empty() ? update_.tag : update_.name).c_str());
        if (!update_.notes.empty()) {
          ImGui::BeginChild("update_notes", ImVec2(0, D(260)), ImGuiChildFlags_Borders);
          // The notes box scrolls by finger on its own: the page's TouchScroll never claims a drag that started here, and this box
          // never claims one the page (or the log viewer) is already dragging.
          drag_cancelled_ |= kinetic::FingerScroll(notes_scroll_, D(1), false, !scroll_.dragging && !log_scroll_.dragging);
          // The release body GitHub serves is HTML plus GitHub Markdown; ImGui renders neither, so the
          // note is flattened to plain prose first (ReleaseNotesPlainText) — otherwise the player reads
          // the tags themselves ("<p align=...>", "<code>", ...) instead of the note.
          launcher::RenderMarkdown(launcher::ReleaseNotesPlainText(update_.notes),
                                   ImGui::GetContentRegionAvail().x - D(6), D(1),
                                   [](const std::string& l) { if (l.rfind("https://", 0) == 0) platform::OpenUrl(l); });
          ImGui::EndChild();
        }
        if (!up_error_.empty()) {
          ImGui::PushStyleColor(ImGuiCol_Text, kBad);
          ImGui::TextWrapped(T("The update could not be installed: %s", "Update tidak bisa dipasang: %s"), up_error_.c_str());
          ImGui::PopStyleColor();
          Note(T("Your installed version is unchanged. Send the logs to share what happened, or install it from the release page.",
               "Versi yang terpasang tidak berubah. Kirim log untuk membagikan apa yang terjadi, atau pasang dari halaman rilis."));
        }
        if (up_stage_ == 1) {
          const unsigned long long total = std::max<unsigned long long>(up_total_, update_.asset_size);
          ImGui::Text(T("Downloading... %llu MB of %llu MB", "Mengunduh... %llu MB dari %llu MB"), up_done_ >> 20, total >> 20);
          ImGui::ProgressBar(total ? float(double(up_done_) / double(total)) : 0.f, ImVec2(-1, D(10)), "");
          Note(T("The download is checked against GitHub's checksum before anything is changed.",
                 "Unduhan diperiksa dengan checksum GitHub sebelum ada yang diubah."));
        } else if (up_stage_ == 2) {
          Note(T("Downloaded and checked. Android asks you to confirm the install; the first time it also asks to allow "
                 "installs from this app. Your saves and settings stay.",
                 "Sudah terunduh dan diperiksa. Android meminta kamu mengonfirmasi pemasangan; pertama kali ia juga meminta "
                 "izin memasang dari aplikasi ini. Save dan pengaturanmu tetap."));
          if (Button(T("INSTALL", "PASANG"))) platform::InstallUpdate();
        } else if (!update_.asset_url.empty()) {
          const std::string size_note = std::string(T("Updating downloads the new app (about ", "Update mengunduh aplikasi baru (sekitar ")) +
                                        std::to_string((update_.asset_size + (1u << 20) - 1) >> 20) +
                                        T(" MB, nothing before you press the button). Your saves and settings stay.",
                                          " MB, tidak ada apa-apa sebelum kamu menekan tombol). Save dan pengaturanmu tetap.");
          Note(size_note.c_str());
          if (Button(T("UPDATE NOW", "UPDATE SEKARANG"))) {
            up_stage_ = 1, up_done_ = up_total_ = 0, up_error_.clear();
            Log("update: downloading %s", update_.asset_name.c_str());
            platform::DownloadUpdate(update_.asset_url, update_.asset_sha256);
          }
        }
        if (Button(T("VIEW ON GITHUB", "LIHAT DI GITHUB"))) platform::OpenUrl(update_.url);
        break;
      default: break;
    }
    if (update_.state != launcher::UpdateInfo::kChecking && Button(T("CHECK NOW", "PERIKSA SEKARANG"))) CheckUpdate();
    GroupTitle(T("ABOUT", "TENTANG"));
    ImGui::Text(T("WWE 2K14 recompiled, %s", "WWE 2K14 hasil recompile, %s"), kVersion);
    ImGui::Text("Recomp by Jarrodfeng.");
    ImGui::Text("Mod by UNKNUW.");
    Note(T("A fan preservation project: the Xbox 360 game, recompiled to run natively. Free and non-commercial. It "
           "needs your own copy of the game; nothing from the game ships with the app. Not affiliated with WWE or 2K.",
           "Proyek preservasi buatan penggemar: game Xbox 360, di-recompile supaya berjalan native. Gratis dan non-komersial. "
           "Butuh salinan game milikmu sendiri; tidak ada bagian game yang disertakan aplikasi ini. Tidak berafiliasi dengan WWE atau 2K."));
  }

  // ---------------------------------------------------------------- actions
  void CheckUpdate() {
    update_ = {};
    update_.state = launcher::UpdateInfo::kChecking;
    platform::CheckForUpdate(kVersion);
  }

  // Session 73: CHECK THIS PHONE.
  void RunCheck() {
    check_ = check::CheckPhone(files_, game_ok_, game_error_, s_.game_name, s_.driver, Ind());
    {  // S114 MALIDIAG: the game's boot check switched this phone to the conservative present (src\present_safe.h): CHECK THIS PHONE and phone.txt say so
      std::ifstream flag(files_ / rdr::present_probe::kFlagFile, std::ios::binary);
      std::string first;
      if (flag && std::getline(flag, first) && !first.empty())
        check_.push_back({1, std::string(Ind() ? "Safe present aktif: " : "Safe present is on: ") + first +
                                   (Ind() ? " (hapus " : " (delete ") + std::string(rdr::present_probe::kFlagFile) +
                                   (Ind() ? " di folder WWE 2K14 untuk membatalkan)" : " in the WWE 2K14 folder to undo)")});
    }
    for (const auto& line : check_) Log("phone check %s: %s", line.level == 0 ? "ok" : line.level == 1 ? "warn" : "FAIL",
                                        line.text.c_str());
  }

  // hand_over false (--share-test): makes the zip, no share sheet.
  void ShareLogs(bool hand_over = true) {
    std::vector<fs::path> out;
    std::error_code ec;
    fs::path newest;
    fs::file_time_type t{};
    for (const auto& e : fs::directory_iterator(logs_, ec)) {
      const std::string n = U8(e.path().filename());
      if (n.rfind("wwe2k14_", 0) != 0 || e.path().extension() != ".log") continue;
      if (U8(e.path().stem()).find('.') != std::string::npos) continue;  // a rotated part (below)
      const auto wt = e.last_write_time(ec);
      if (newest.empty() || wt > t) newest = e.path(), t = wt;
    }
    if (!newest.empty()) out.push_back(newest);
    // Part 8: a long run's log rotates every 5 MB (SDK log_max_file_size_mb): wwe2k14_004.log is its newest part,
    // wwe2k14_004.N.log older ones. The oldest kept (the highest N) has the run's start - the GPU, its driver and
    // features - which a tester's log lacked: that one goes too.
    if (!newest.empty()) {
      const std::string base = U8(newest.stem()) + ".";
      fs::path oldest;
      long most = 0;
      for (const auto& e : fs::directory_iterator(logs_, ec)) {
        const std::string n = U8(e.path().filename());
        // wwe2k14_004.N.log: the name minus base and ".log" (wwe2k14_004.log itself starts with base too).
        if (n.rfind(base, 0) != 0 || n.size() <= base.size() + 4 || e.path().extension() != ".log") continue;
        const std::string mid = n.substr(base.size(), n.size() - base.size() - 4);
        if (mid.empty() || mid.find_first_not_of("0123456789") != std::string::npos || mid.size() > 6) continue;
        if (const long k = std::stol(mid); k > most) most = k, oldest = e.path();
      }
      if (!oldest.empty()) out.push_back(oldest);
    }
    // Session 73 (Jarrod: testers send ONE file): everything goes into logs/share/wwe2k14_report_NNN.zip, report.txt
    // first (share_report.h). The files one by one, as before, only when the zip cannot be written.
    if (!newest.empty()) Log("share: game log %s", U8(newest.filename()).c_str());
    const fs::path zip = ShareZip(newest, out.size() > 1 ? out[1] : fs::path());
    out.push_back(logs_ / "launcher.log");
    // Session 73: the last run's start-up record and Android's reason for its end (and its native crash record).
    for (const char* extra : {"startup.txt", "stderr.txt", "last_game_exit.txt", "last_game_exit_trace.bin", "last_launcher_exit.txt", "run_history.txt", "touch_editor.txt"}) {
      if (fs::is_regular_file(logs_ / extra, ec)) out.push_back(logs_ / extra);
    }
    // Session 168 (log rotation): the _prev and crash_* sessions go too, zip or no zip.
    for (const fs::path& f : log_rotation::PrevAndCrashFiles(logs_)) out.push_back(f);
    if (!zip.empty()) out = {zip};
    if (!hand_over) return;
    size_t dropped = 0;
    if (zip.empty()) {  // S108 MOB: the files one by one go out redacted too (copies in logs/share/plain, the originals are not shared)
      const fs::path plain_dir = logs_ / "share" / "plain";
      fs::remove_all(plain_dir, ec);
      fs::create_directories(plain_dir, ec);
      std::vector<fs::path> copies;
      for (const fs::path& f : out) {
        const fs::path c = plain_dir / f.filename();
        if (report_redact::RedactFileByKind(f, c, report_redact::PhoneRules())) copies.push_back(c);  // (review D1: the .bin binary-safe)
        else fs::remove(c, ec);  // (S108 review: a part-written copy is not left behind)
      }
      dropped = out.size() - copies.size();
      out = copies;
    }
    if (newest.empty()) ShowToast(T("No game log yet: sharing the launcher's log", "Belum ada log game: membagikan log launcher"));
    // S108 review: the zip failed and some copies could not be written either (most likely a full phone): say so, never a silent short set
    if (dropped)
      ShowToast(std::to_string(dropped) +
                    T(" of the log files could not be prepared for sharing (is the phone's storage full?)",
                      " dari file log tidak bisa disiapkan untuk dibagikan (apakah penyimpanan HP penuh?)"),
                8000);
    platform::Share(out);
  }

  // The zip SHARE sends: report.txt, the game log (and its oldest kept part), frames_NNN.csv, the start-up record,
  // Android's exit record, the launcher's log and settings, phone.txt (CHECK THIS PHONE). Empty when it failed.
  fs::path ShareZip(const fs::path& game_log, const fs::path& oldest_part) {
    std::error_code ec;
    const fs::path logs = logs_, dir = logs / "share";
    fs::create_directories(dir, ec);
    // NNN: wwe2k14_116.log -> 116.
    std::string num;
    if (!game_log.empty()) num = U8(game_log.stem()).substr(8);
    const fs::path frames = num.empty() ? fs::path() : logs / fs::u8path("frames_" + num + ".csv");
    const fs::path memory = num.empty() ? fs::path() : logs / fs::u8path("mem_" + num + ".csv");  // Session 95 (HANG)
    const fs::path path = dir / fs::u8path("wwe2k14_report_" + (num.empty() ? std::string("none") : num) + ".zip");
    // Only the newest report stays (they are copies of the logs).
    for (const auto& e : fs::directory_iterator(dir, ec)) {
      const std::string n = U8(e.path().filename());
      if (n.rfind("wwe2k14_report_", 0) == 0 && e.path() != path) fs::remove(e.path(), ec);
    }
    if (check_.empty()) RunCheck();
    report::Inputs in;
    in.launcher_version = kVersion;
    in.last_run = check::LastRun(logs_);  // v0.6.2: report.txt keeps English; last_run_ follows the picked language
    if (rung_.rung > 0) in.rung_text = "step " + std::to_string(rung_.rung) + " (" + ladder::RungWords(rung_.rung) + ")";
    in.logs_dir = logs;
    if (!oldest_part.empty()) in.game_logs.push_back(oldest_part);
    if (!game_log.empty()) in.game_logs.push_back(game_log);
    in.frames_csv = frames;
    in.cpu_text = mlauncher::cpu::PhoneText();  // S108 MOB
    // v0.6.0 (driver packs): the driver the launcher has chosen now, for report.txt's driver line.
    in.driver_id = s_.driver;
    if (const UserDriver* u = FindUserDriver(s_.driver)) {
      in.driver_name = u->name;
      in.driver_version = u->version;
      in.driver_library = u->library;
    } else if (!s_.driver.empty()) {
      for (const auto& d : kDrivers)
        if (s_.driver == d.file) in.driver_name = d.name;
      in.driver_library = s_.driver;
    }
    const report_redact::Rules rules = report_redact::PhoneRules();  // S108 MOB: everything below goes through it
    const std::string text = report_redact::Redact(report::Build(in), rules);
    std::string phone;
    static const char* const kMarks[3] = {"OK", "!", "X"};
    for (const auto& line : check_) phone += std::string(kMarks[std::clamp(line.level, 0, 2)]) + "  " + line.text + "\n";

    zip::Writer z(path);
    bool ok = z.ok() && z.AddText("report.txt", text);
    // S105 C0b: what the log says was not drawn, per mode (never fails the zip: a log it cannot read becomes a line saying so)
    if (ok) ok = z.AddText("findings.txt", report_redact::Redact(report_findings::Build(in.game_logs, "this phone's game log"), rules));
    // S108 MOB: each file is redacted in pieces into a temp file (about 2 MiB of memory whatever its size), and that is what is zipped.
    // (S108 review D1: by its kind: the text types through the text redaction, last_game_exit_trace.bin - a tombstone protobuf or ANR text -
    // through the binary-safe pass, which keeps its size and structure)
    const fs::path plain = dir / "redacting.tmp";
    auto add = [&](const fs::path& f) {
      if (!ok || f.empty() || !fs::is_regular_file(f, ec)) return;
      ok = report_redact::RedactFileByKind(f, plain, rules) && z.AddFile(U8(f.filename()), plain);
      fs::remove(plain, ec);
    };
    add(game_log);
    add(oldest_part);
    add(frames);
    add(memory);
    // Session 168 (log rotation): the previous session (_prev) and the abnormal ones (crash_*) ride
    // along with the current session - those three are all the folder keeps now.
    for (const fs::path& f : log_rotation::PrevAndCrashFiles(logs)) add(f);
    add(num.empty() ? fs::path() : logs / fs::u8path("flight_" + num + ".txt"));  // S105 A6W: the run's stack dump (loader watch / stall / hang), when the game wrote one
    // S166: touch_editor.txt, the button editor's own lines (TouchOverlay.java): opened, closed,
    // a combo made / changed / deleted, the layout written - the only editor evidence a report carries.
    for (const char* extra : {"startup.txt", "stderr.txt", "hang.txt", "last_game_exit.txt", "last_game_exit_trace.bin", "last_launcher_exit.txt", "run_history.txt", "touch_editor.txt"}) add(logs / extra);
    // S168: a missing editor marker says so in the zip, with the folder that was searched - before,
    // its absence was silent and a report could not tell "editor never ran" from "write failed".
    if (ok && !fs::is_regular_file(logs / "touch_editor.txt", ec))
      ok = z.AddText("touch_editor.txt",
                     report_redact::Redact("no touch_editor.txt in " + U8(logs) +
                                               " when this report was made: the button editor has not left a line "
                                               "there, or its write failed (the launcher log says which folder was "
                                               "searched at start).\n",
                                           rules));
    add(files_ / rdr::present_probe::kFlagFile);  // S114 MALIDIAG: the present band-aid's flag, when the game wrote one
    // Session 98: the last tron export's timings and progress (our own numbers, no game data) for the speed work
    add(TronsDir() / "timings.json");
    add(TronsDir() / "progress.json");
    Log("share: report zip %s", U8(path).c_str());  // before the copy, so the zip's launcher.log has it
    add(logs / "launcher.log");
    add(SettingsPath());
    if (ok) ok = z.AddText("phone.txt", report_redact::Redact(phone, rules));
    const size_t entries = z.count();
    ok = z.Finish() && ok;
    if (!ok) {
      Log("share: could not write %s: sharing the files one by one", U8(path).c_str());
      fs::remove(path, ec);
      return {};
    }
    Log("share: %s written, %zu files, %llu bytes", U8(path).c_str(), entries,
        static_cast<unsigned long long>(fs::file_size(path, ec)));
    return path;
  }

  // ------------------------------------------------------------ Session 93: the shader precompile (M6 step 2)
  // The PC launcher's logic (launcher_main.cpp PrecompileKey / StartPrecompile / PollPrecompile), for the phone, where the game
  // is another process and an activity: before the first PLAY after an install, an update or a setting that changes the
  // translation store's key (PrecompileKey, mobile_settings.h), the launcher starts the game once in its precompile mode
  // (--wwe2k14_precompile=FILE, src\precompile.h). That run translates the shader list's variants (the V lines) into the phone's
  // store and makes the stored pipelines; GameActivity shows "Preparing shaders 120 / 462" from the progress file, and when the
  // game has written its last state it writes precompile_return.txt and brings this launcher back; the launcher then writes
  // the stamp and goes on with the PLAY (the same wm30 match) at once. The stamp holds the key of the last precompile that
  // ended ("done", or "failed" - a timeout is not retried until the key changes, so a slow phone is not made to wait at every
  // PLAY): the same key = no second run. Only under TRUE NATIVE (the store is on under it, src\d3d_owned.h).
  fs::path PrecompileStampPath() const { return files_ / "precompile_stamp.txt"; }
  fs::path PrecompileProgressPath() const { return files_ / "precompile_progress.json"; }
  fs::path PrecompileReturnPath() const { return files_ / "precompile_return.txt"; }
  fs::path PrecompilePendingPath() const { return files_ / "precompile_pending.txt"; }
  fs::path RestartPlayPath() const { return files_ / "restart_play.txt"; }  // v0.6.0: the settings panel's restart marker (LauncherActivity writes it)
  static bool PrecompileSupported() {
    return std::string(platform::Name()) == "android" || std::getenv("WWE2K14_PRECOMPILE") != nullptr;  // (the PC test build: by hand)
  }
  // (Session 93 review: + the game's libraries - a dev / tester APK with a new SDK keeps the same VERSION; as the PC launcher's
  // key has the exe and DLLs' size and time.)
  std::string CurrentPrecompileKey() const {
    std::string libs;
    for (const char* f : {"librexgpu-xenos.so", "libmain.so"}) {
      std::error_code ec;
      const fs::path p = platform::NativeLibDir() / f;
      const auto size = fs::file_size(p, ec);
      libs += std::string(f) + " " + std::to_string((unsigned long long)(ec ? 0 : size)) + " " +
              std::to_string((long long)fs::last_write_time(p, ec).time_since_epoch().count()) + "; ";
    }
    return libs + PrecompileKey(s_, kVersion, platform::DeviceKey());
  }
  bool NeedPrecompile() const {
    if (!PrecompileSupported() || !WantsPrecompile(s_)) return false;
    std::ifstream f(PrecompileStampPath());
    std::string state, key;
    std::getline(f, state), std::getline(f, key);
    return key != CurrentPrecompileKey();  // (no stamp: key empty)
  }
  void WriteStamp(const std::string& state) {
    std::ofstream(PrecompileStampPath(), std::ios::trunc) << state << "\n" << CurrentPrecompileKey() << "\n";
  }
  LaunchContext MakeContext(int wm30) {
    SyncSuperstarsKey(true);  // Session 98 (importer review): GameArgs reads s_.superstars right after this
    LaunchContext c;
    c.game_path = address_.rfind("content://", 0) == 0 ? kGameFdToken : read_path_;
    std::error_code ec;
    if (fs::is_directory(DlcDir(), ec)) c.dlc_dir = U8(DlcDir());
    if (fs::is_directory(uf_.root / "mods" / "superstars", ec)) c.mods_dir = U8(uf_.root / "mods");  // Session 98 (Superstar Importer)
    // Lane 286; S114 TRONSPHONE: a video in the titantron folder (a replacement or a custom tron) hands the game the mods folder too
    if (s_.music && (MusicHasContent() || tfiles::AnyVideo(uf_.root / "mods" / "titantron")))
      c.music_dir = U8(uf_.root / "mods"), c.music_themes = music::HasAnyTheme(uf_.root / "mods");
    platform::ScreenSize(c.screen_w, c.screen_h);
    c.wm30 = wm30;
    c.rung = rung_.rung;  // Session 95 (LADDER)
    if (const UserDriver* u = FindUserDriver(s_.driver)) {  // part 8: an imported driver, from its own folder
      c.driver_library = u->library;
      c.driver_dir = U8(platform::DriversDir() / fs::u8path(u->folder)) + "/";
    }
    // S172: the crowd guard's inputs (mobile_settings.h GameArgs). The GPU
    // name is the cached CHECK THIS PHONE reading only - MakeContext also
    // runs for the precompile and the diagnostic arms, and must not start
    // a phone check of its own; the renderer guards the compute either
    // way. RAM is read fresh: it is one small file, and the 4 GB class
    // cap should not wait for a check the player may never open.
    c.gpu_name = gpu_name_;
#if !defined(_WIN32)
    {
      std::ifstream mem("/proc/meminfo");
      std::string key, unit;
      uint64_t kb = 0;
      while (mem >> key >> kb >> unit) {
        if (key == "MemTotal:") {
          c.ram_mb = kb >> 10;
          break;
        }
      }
    }
#endif
    return c;
  }
  // The precompile run: the Play's arguments (same graphics, same driver: the keys the play will ask for) without the match
  // to jump into and without the driver trial (that belongs to the real game: it must not be used up here).
  void StartPrecompile(int wm30) {
    if (TronsBlock("PLAY", "MAIN")) return;  // Session 98
    LaunchContext pc = MakeContext(-1);
    pc.rung = 0;  // (Safe Mode steps are for the play: one shader worker would make the precompile overrun its deadline)
    std::vector<std::string> args = GameArgs(s_, pc);
    LogoSlotsBeforeRun(args);  // S113 LOGOSLOTS-F
    args.push_back("--wwe2k14_precompile=" + U8(PrecompileProgressPath()));
    std::error_code ec;
    fs::remove(PrecompileProgressPath(), ec);
    fs::remove(PrecompileReturnPath(), ec);
    std::ofstream(PrecompilePendingPath(), std::ios::trunc) << wm30 << "\n";
    std::string line;
    for (const auto& a : args) line += " " + a;
    Log("PRECOMPILE (key: %s):%s", CurrentPrecompileKey().c_str(), line.c_str());
    platform::TouchChoice t;
    t.mode = 2;  // (TouchOverlay.MODE_OFF: nothing to play)
    platform::StartGame(args, address_, t);
  }
  // At the launcher's start: the precompile that was running has ended (or the game died).
  void ResumeAfterPrecompile() {
    std::error_code ec;
    if (!fs::exists(PrecompilePendingPath(), ec)) return;
    int wm30 = -1;
    {
      std::ifstream f(PrecompilePendingPath());
      f >> wm30;
    }
    std::string state;
    {
      std::ifstream f(PrecompileReturnPath());
      std::getline(f, state);
    }
    fs::remove(PrecompilePendingPath(), ec);
    fs::remove(PrecompileReturnPath(), ec);
    Log("precompile: ended with \"%s\" (match %d)", state.c_str(), wm30);
    if (state == "cancelled") {
      // (Session 93 review: the game it was for starts once without it; no stamp, so the next PLAY prepares again.)
      ShowToast(T("Shaders will be prepared at the next PLAY", "Shader akan disiapkan saat MAIN berikutnya"), 6000);
      if (game_ok_) resume_play_ = true, resume_wm30_ = wm30, resume_skip_precompile_ = true;
    } else if (state.empty()) {  // no marker: the game's process died (Android closed it, or it crashed)
      WriteStamp("failed");
      ShowToast(T("Shader preparation stopped unexpectedly (see the game log). PLAY starts the game without it.",
              "Persiapan shader berhenti tiba-tiba (lihat log game). MAIN memulai game tanpa itu."),
          10000);
    } else {
      WriteStamp(state == "done" ? "done" : "failed");
      if (state != "done")
        ShowToast(T("Shader preparation did not finish in time: playing without it. It is tried again after an update or a settings change.",
              "Persiapan shader tidak selesai tepat waktu: bermain tanpanya. Dicoba lagi setelah update atau perubahan pengaturan."),
          8000);
      if (game_ok_) resume_play_ = true, resume_wm30_ = wm30, resume_skip_precompile_ = true;
    }
  }

  // v0.6.0: the settings panel's RESTART asked the launcher to come back and play again (LauncherActivity writes
  // restart_play.txt when it sees EXTRA_RESTART_GAME). The precompile resume's pattern: the marker is deleted before
  // anything is armed, so a refused PLAY — or a crash before it — can never play again on its own. The PLAY itself goes
  // through the resume slot a few frames later, with no precompile skip: the restart is for changed settings, and the
  // render scale is in the precompile key, so the preparation still runs first when it is due.
  void ResumeAfterRestart() {
    std::error_code ec;
    if (!fs::exists(RestartPlayPath(), ec)) return;
    fs::remove(RestartPlayPath(), ec);
    Log("restart: the settings panel asked to play again");
    if (game_ok_) resume_play_ = true, resume_wm30_ = -1, resume_skip_precompile_ = false;
  }

  // ------------------------------------------------------------ Session 95: DIAGNOSTIC RUN (src\diag_plan.h, src\diag.h)
  // One button, hands-free, about 3 minutes, one zip (Jarrod, 2026-11-06). Each arm is one run of the game (the precompile's
  // pattern): the launcher writes diag_pending.txt and starts the game with the arm's flags (a copy of GameArgs with the arm's
  // change - the player's settings are never edited); the route ends with `quit`, which brings the launcher back (a crash or
  // the player's Back does too); ResumeAfterDiag then copies that arm's logs into the run folder and starts the next arm
  // (after a short pause with a CANCEL), or builds the zip. The game's own watchdog (src/diag.h) ends a stuck arm. A run
  // folder without a zip is finished the next time the launcher starts (unfinished arms are named in the zip).
  fs::path DiagRoot() const { return logs_ / "diag"; }  // (a diagnostic run's folders are logs too: its arms' stages.log, hang.txt,
  // timelines and shots live here; the zip goes to logs/share)
  fs::path DiagPendingPath() const { return files_ / "diag_pending.txt"; }
  fs::path DiagLastZipPath() const { return files_ / "diag_last_zip.txt"; }
  struct DiagRun {
    fs::path run;
    size_t idx = 0;
    long start = 0, arm_start = 0;
    bool long_run = false;
    bool running = false;  // review F13: an arm was started and has not been collected yet
    std::vector<wwe2k14::diag_plan::Arm> arms;
    std::vector<std::string> skipped;
  };
  static long DiagNow() { return long(std::time(nullptr)); }
  static std::vector<std::string> DiagReadLines(const fs::path& p) {
    std::vector<std::string> v;
    std::ifstream f(p);
    for (std::string l; std::getline(f, l);)
      if (!l.empty()) v.push_back(l);
    return v;
  }
  static void DiagWrite(const fs::path& p, const std::string& text) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream(p, std::ios::binary | std::ios::trunc) << text;
  }
  void DiagSave(const DiagRun& r) {
    std::string t = U8(r.run) + "\n" + std::to_string(r.idx) + "\n" + std::to_string(r.start) + "\n" +
                    std::to_string(r.arm_start) + "\n" + (r.long_run ? "1" : "0") + "\n";
    for (const auto& a : r.arms) t += "arm|" + a.id + "|" + a.title + "|" + (a.full ? "1" : "0") + "|" + std::to_string(a.est_s) + "\n";
    for (const auto& s : r.skipped) t += "skip|" + s + "\n";
    if (r.running) t += "running|1\n";
    DiagWrite(DiagPendingPath(), t);
  }
  bool DiagLoad(DiagRun& r) {
    const auto v = DiagReadLines(DiagPendingPath());
    if (v.size() < 5) return false;
    r.run = fs::u8path(v[0]);
    r.idx = size_t(std::atol(v[1].c_str()));
    r.start = std::atol(v[2].c_str()), r.arm_start = std::atol(v[3].c_str());
    r.long_run = v[4] == "1";
    for (size_t i = 5; i < v.size(); ++i) {
      if (v[i].rfind("skip|", 0) == 0) {
        r.skipped.push_back(v[i].substr(5));
      } else if (v[i] == "running|1") {
        r.running = true;
      } else if (v[i].rfind("arm|", 0) == 0) {
        std::vector<std::string> f;
        std::stringstream ss(v[i].substr(4));
        for (std::string x; std::getline(ss, x, '|');) f.push_back(x);
        if (f.size() == 4) r.arms.push_back({f[0], f[1], f[2] == "1", std::atoi(f[3].c_str())});
      }
    }
    return !r.arms.empty() && r.idx < r.arms.size() + 1;
  }
  int DiagBudget(const DiagRun& r) const { return r.long_run ? 300 : 180; }

  void StartDiag() {
    if (TronsBlock("The diagnostic run", "Diagnosis")) return;  // Session 98
    namespace dp = wwe2k14::diag_plan;
    if (!game_ok_) {
      GoPage(kGameFiles);
      ShowToast(T("Choose your game files first", "Pilih file game kamu dulu"));
      return;
    }
    // Session 73: 16 KB memory pages would break the game's memory: the same refusal as PLAY (review F11).
    if (const std::string pages = check::PageSizeProblem(Ind()); !pages.empty()) {
      Log("DIAGNOSTIC RUN refused: %s", pages.c_str());
      ShowToast(pages, 10000);
      return;
    }
    DiagRun r;
    r.start = DiagNow();
    r.long_run = diag_long_;
    r.run = DiagRoot() / ("run_" + std::to_string(r.start));
    std::error_code ec;
    // An earlier run's folders are not needed any more; diag/cache stays (the arms after arm 0 use it: review F10).
    for (const auto& e : fs::directory_iterator(DiagRoot(), ec))
      if (U8(e.path().filename()).rfind("run_", 0) == 0) fs::remove_all(e.path(), ec);
    fs::create_directories(r.run / "save", ec);
    std::vector<std::string> base = GameArgs(s_, MakeContext(-1));
    std::string flat;
    for (const auto& a : base) flat += a + "\n";
    DiagWrite(r.run / "base_flags.txt", flat);
    DiagWrite(r.run / "route_full.txt", dp::Route(true, true));  // hold: the route never quits the game (review F2)
    DiagWrite(r.run / "route_entrance.txt", dp::Route(false, true));
    DiagWrite(r.run / "route_vertex.txt", dp::Route(false, true, true));
    DiagWrite(r.run / "system.txt", std::string("WWE 2K14 phone diagnostic run (Session 95)\nLauncher: ") + kVersion + "\nplatform: " +
                                        platform::Name() + "\ndevice key: " + platform::DeviceKey() + "\n\n" +
                                        mlauncher::diag::SystemText("start"));
    DiagWrite(r.run / "launcher_settings.json", mlauncher::diag::ReadSmall(SettingsPath(), 65536));
    r.arms = dp::PlanArms(base, &r.skipped, true);
    r.idx = 0;
    diag_zip_.clear();
    DiagStartArm(r);
  }
  void DiagStartArm(DiagRun& r) {
    namespace dp = wwe2k14::diag_plan;
    const dp::Arm arm = r.arms[r.idx];
    std::vector<std::string> args = dp::ArmArgs(arm, DiagReadLines(r.run / "base_flags.txt"));
    const fs::path adir = r.run / ("arm" + arm.id);
    std::error_code ec;
    fs::create_directories(adir, ec);
    // (indexes 1 and 2 always run in full: the storage arm and the vertex truth are not cut by arm 0's time - review F9)
    const int arm_s = r.idx <= 2 ? arm.est_s * 2 + 30 : std::max(30, std::min(arm.est_s * 2 + 30, DiagBudget(r) + 60 - int(DiagNow() - r.start)));
    const std::string route = U8(r.run / dp::RouteFile(arm));
    for (const std::string& a : dp::DiagArgs(U8(r.run), arm.id, route, arm_s, U8(adir / "device.json"), true)) {
      const size_t eq = a.find('=');
      dp::SetFlag(args, a.substr(2, eq - 2), a.substr(eq + 1));
    }
    dp::SetFlag(args, "user_data_root", U8(r.run / "save"));  // a save of its own: the player's is never touched
    if (arm.id != "0") dp::SetFlag(args, "cache_root", U8(DiagRoot() / "cache"));
    dp::RemoveFlag(args, "wwe2k14_wm30");
    dp::RemoveFlag(args, "wwe2k14_perf_overlay");
    r.arm_start = DiagNow();
    r.running = true;
    DiagSave(r);
    std::string line;
    for (const auto& a : args) line += " " + a;
    DiagWrite(adir / "command.txt", line + "\n");
    Log("DIAGNOSTIC RUN arm %s (%s):%s", arm.id.c_str(), arm.title.c_str(), line.c_str());
    platform::TouchChoice t;
    t.mode = 2;  // (TouchOverlay.MODE_OFF: the route drives the pad)
    platform::StartGame(args, address_, t);
  }
  // From the constructor: a diagnostic arm that was running has ended (or the game died).
  void ResumeAfterDiag() {
    namespace dp = wwe2k14::diag_plan;
    std::error_code ec;
    diag_arm_ended_ = fs::exists(DiagPendingPath(), ec);  // (an arm of the diagnostic run is not a player run: LadderStart does not record it)
    if (!fs::exists(DiagPendingPath(), ec)) {
      const auto z = DiagReadLines(DiagLastZipPath());
      if (!z.empty() && fs::exists(fs::u8path(z[0]), ec)) diag_zip_ = fs::u8path(z[0]), diag_result_ = z.size() > 1 ? z[1] : std::string();
      return;
    }
    DiagRun r;
    if (!DiagLoad(r)) {
      fs::remove(DiagPendingPath(), ec);
      return;
    }
    if (r.idx < r.arms.size() && r.running) {
      const auto& arm = r.arms[r.idx];
      const fs::path adir = r.run / ("arm" + arm.id);
      // The arm's own game log, frame CSV and start-up records. Only its own: the newest run number above every number already in
      // the run folder (the next launch touches the older log; the time window alone also took the arm before: zip 59.7 MB, diag3).
      // The log is cut (src/diag_logcut.h: repeated line shapes folded).
      namespace lc = wwe2k14::diag_logcut;
      const long age_limit = DiagNow() - r.arm_start + 5;
      auto age_of = [&](const fs::directory_entry& e) {
        return std::chrono::duration_cast<std::chrono::seconds>(fs::file_time_type::clock::now() - e.last_write_time(ec)).count();
      };
      long have = -1, mine = -1;
      for (const auto& e : fs::recursive_directory_iterator(r.run, ec))
        if (e.is_regular_file()) have = std::max(have, lc::NumberOf(U8(e.path().filename())));
      for (const auto& e : fs::directory_iterator(logs_, ec)) {
        const std::string n = U8(e.path().filename());
        const long num = lc::NumberOf(n);
        if (n.rfind("wwe2k14_", 0) == 0 && n.find("_prev") == std::string::npos && e.is_regular_file() && num > have && age_of(e) <= age_limit) mine = std::max(mine, num);
      }
      if (mine < 0) {  // Session 168 (log rotation): the numbering restarted under the arm (a PLAY
                       // rotated the folder between arms), so no number is above `have` any more.
                       // Rotation keeps one numbered session in logs/, so the newest log inside
                       // the arm's time window is the arm's own.
        long best_age = age_limit + 1;
        for (const auto& e : fs::directory_iterator(logs_, ec)) {
          const std::string n = U8(e.path().filename());
          const long num = lc::NumberOf(n);
          if (n.rfind("wwe2k14_", 0) != 0 || !e.is_regular_file() || num < 0) continue;
          if (n.find("_prev") != std::string::npos) continue;  // the previous session, never the arm's
          if (const long age = age_of(e); age <= age_limit && age < best_age) best_age = age, mine = num;
        }
      }
      for (const auto& e : fs::directory_iterator(logs_, ec)) {
        const std::string n = U8(e.path().filename());
        const bool numbered = (n.rfind("wwe2k14_", 0) == 0 && e.path().extension() == ".log") || n.rfind("frames_", 0) == 0 || n.rfind("mem_", 0) == 0;
        const bool other = n.rfind("timeline_", 0) == 0 || n == "startup.txt" || n == "stderr.txt" || n == "hang.txt" || n == "last_game_exit.txt" || n == "last_game_exit_trace.bin";
        if (!e.is_regular_file() || !(numbered || other)) continue;
        if (numbered ? lc::NumberOf(n) != mine : age_of(e) > age_limit) continue;
        if (e.path().extension() == ".log") {
          std::ifstream in(e.path(), std::ios::binary);
          std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
          DiagWrite(adir / e.path().filename(), lc::Cut(text));
        } else {
          fs::copy_file(e.path(), adir / e.path().filename(), fs::copy_options::overwrite_existing, ec);
        }
      }
      const auto st = DiagReadLines(adir / "state.json");
      const bool reached_done = !st.empty() && st[0].find("\"done\"") != std::string::npos;
      // Which stage the route stopped at (the game's stages.log): a failed route must look failed (run 6629: every arm ended in 3 s).
      std::string stages;
      for (const auto& l : DiagReadLines(adir / "stages.log")) stages += l + "\n";
      const bool cancelled = fs::exists(adir / "cancel.txt", ec);
      const std::string failure = cancelled ? std::string() : wwe2k14::diag_plan::RouteFailure(stages, DiagNow() - r.arm_start);
      const std::string verdict = cancelled ? "cancelled by the player" : !failure.empty() ? failure : reached_done ? "route reached done" : "route reached done (state.json says otherwise)";
      DiagWrite(adir / "exit.txt", verdict + "\nlast state: " + (st.empty() ? std::string("(none)") : st[0]) + "\nelapsed_s " +
                                       std::to_string(DiagNow() - r.arm_start) + "\n");
      Log("diagnostic run: arm %s ended: %s", arm.id.c_str(), verdict.c_str());
      ++r.idx;
      r.running = false;
      if (fs::exists(adir / "cancel.txt", ec)) {  // the player's Back: the chain stops here (review F14)
        r.skipped.push_back("(the rest): cancelled by the player (Back)");
        r.idx = r.arms.size();
      }
    }
    // (the first two relaunch arms, indexes 1 and 2, always run: the storage arm and the vertex truth are never cut by arm 0's time - review F9)
    while (r.idx < r.arms.size() && r.idx > 2) {
      if (int(DiagNow() - r.start) + r.arms[r.idx].est_s > DiagBudget(r)) {
        r.skipped.push_back(r.arms[r.idx].id + ": skipped, the time budget (" + std::to_string(DiagBudget(r)) + " s) would be passed");
        ++r.idx;
      } else {
        break;
      }
    }
    if (r.idx < r.arms.size()) {  // the next arm starts in a few seconds; CANCEL on LOGS AND UPDATES stops here
      DiagSave(r);
      diag_next_at_ = SDL_GetTicks() + 6000;
      page_ = kHelp;
      ShowToast(T("Diagnostic run: the next step starts in a few seconds", "Diagnosis: langkah berikutnya mulai dalam beberapa detik"), 6000);
      return;
    }
    DiagFinish(r);
  }
  void DiagFinish(DiagRun& r) {
    std::error_code ec;
    std::string summary, failed;
    for (const auto& a : r.arms) {
      const auto ex = DiagReadLines(r.run / ("arm" + a.id) / "exit.txt");
      // (an arm cut by the time budget or the player's Back never got a folder: it did not fail, it did not run)
      const bool started = fs::is_directory(r.run / ("arm" + a.id), ec);
      const std::string line = ex.empty() ? std::string(started ? "did not finish / no exit record" : "did not run") : ex[0];
      if (line.rfind("ROUTE FAILED", 0) == 0 || (ex.empty() && started)) failed = failed.empty() ? "arm " + a.id + ": " + line : failed;
      summary += "arm " + a.id + " (" + a.title + "): " + line + "\n";
    }
    for (const auto& s : r.skipped) summary += "skipped " + s + "\n";
    if (!failed.empty()) summary = "RESULT: THE ROUTE FAILED (" + failed + "). The pictures and numbers are incomplete.\n" + summary;
    DiagWrite(r.run / "arm_summary.txt", summary);
    DiagWrite(r.run / "system_end.txt", mlauncher::diag::SystemText("end") + "elapsed_s " + std::to_string(DiagNow() - r.start) + "\n");
    for (const char* extra : {"launcher.log"}) {
      if (fs::is_regular_file(logs_ / extra, ec)) fs::copy_file(logs_ / extra, r.run / extra, fs::copy_options::overwrite_existing, ec);
    }
    const fs::path dir = logs_ / "share";
    fs::create_directories(dir, ec);
    for (const auto& e : fs::directory_iterator(dir, ec))
      if (U8(e.path().filename()).rfind("wwe2k14_diag_", 0) == 0) fs::remove(e.path(), ec);
    const fs::path zip = dir / fs::u8path("wwe2k14_diag_" + std::to_string(r.start) + ".zip");
    zip::Writer z(zip);
    bool ok = z.ok() && z.AddText("about.txt", std::string("WWE 2K14 phone diagnostic run (Session 95)\nLauncher: ") + kVersion +
                                                   "\nRead with: py -I tools/native/diag_read.py THIS.zip\nThe pictures in shots/ are small "
                                                   "pictures of the game, made on this phone; they are in this zip only.\n");
    for (const auto& e : fs::recursive_directory_iterator(r.run, ec)) {
      if (!ok) break;
      if (!e.is_regular_file()) continue;
      const std::string name = fs::relative(e.path(), r.run, ec).generic_string();
      if (name.rfind("save/", 0) == 0 || name.rfind("cache/", 0) == 0 || e.path().extension() == ".part" || e.path().extension() == ".rgba") continue;
      // S108 MOB: the files are redacted (PhoneRules) in pieces into a temp file; the pictures (shots/) are zipped as they are.
      // (S108 review D1: by an explicit list of text types, as the PC's diagnostic zip; anything else - the arm's copy of
      // last_game_exit_trace.bin - takes the binary-safe pass, never the text one)
      if (report_redact::KindOf(e.path()) == report_redact::Kind::kPicture) {
        ok = z.AddFile(name, e.path());
        continue;
      }
      const fs::path plain = dir / "redacting.tmp";
      ok = report_redact::RedactFileByKind(e.path(), plain, report_redact::PhoneRules()) && z.AddFile(name, plain);
      fs::remove(plain, ec);
    }
    ok = z.Finish() && ok;
    fs::remove(DiagPendingPath(), ec);
    if (ok) {
      diag_zip_ = zip;
      DiagWrite(DiagLastZipPath(), U8(zip) + "\n" + failed + "\n");
      diag_result_ = failed;
      fs::remove_all(r.run, ec);  // the zip holds everything that matters; the folder would double the storage (review F5)
      Log("diagnostic run: zip %s (%llu bytes)", U8(zip).c_str(), (unsigned long long)fs::file_size(zip, ec));
      ShowToast(failed.empty() ? T("Diagnostic run done: see LOGS AND UPDATES to share it", "Diagnosis selesai: lihat LOG DAN UPDATE untuk membagikannya")
                             : T("Diagnostic run did NOT complete: see LOGS AND UPDATES", "Diagnosis TIDAK selesai: lihat LOG DAN UPDATE"),
          8000);
    } else {
      Log("diagnostic run: could not write %s", U8(zip).c_str());
      ShowToast(T("Could not write the diagnostic zip", "Tidak bisa menulis zip diagnosis"), 8000);
    }
    page_ = kHelp;
  }
  void DiagCancel() {
    DiagRun r;
    diag_next_at_ = 0;
    if (DiagLoad(r)) {
      r.skipped.push_back("(the rest): cancelled by the player");
      r.idx = r.arms.size();
      DiagFinish(r);
    }
  }
  // Every frame: the pause between arms ends.
  void DiagFrame() {
    if (diag_next_at_ && SDL_GetTicks() >= diag_next_at_) {
      diag_next_at_ = 0;
      DiagRun r;
      if (DiagLoad(r) && r.idx < r.arms.size()) DiagStartArm(r);
    }
  }
  void DiagHelpUi() {
    GroupTitle(T("DIAGNOSTIC RUN", "JALANKAN DIAGNOSIS"));
    if (diag_next_at_) {
      if (Button(T("CANCEL THE DIAGNOSTIC RUN", "BATALKAN DIAGNOSIS"))) DiagCancel();
      Note(T("The next step starts in a few seconds.", "Langkah berikutnya mulai dalam beberapa detik."));
      return;
    }
    if (diag_confirm_) {
      Note(T("The game will look strange during the run (flat grey or black scenes): that is on purpose.",
             "Game akan terlihat aneh selama diagnosis (adegan abu-abu datar atau hitam): itu disengaja."));
      Note(T("Plays a short scripted Quick Match by itself (about 3 minutes, the game closes and reopens between steps) and "
             "saves what this phone's GPU reports, the game's logs, timing, and small pictures of a few scenes, then repeats the "
             "entrance with one setting changed. Don't touch the phone while it runs. If the app closes by itself, open it again: the run goes on. Your saves and settings are not touched; "
             "the zip holds small pictures of the game. A hot phone makes it slower: let it cool first.",
             "Memainkan Quick Match singkat yang sudah ditulis skripnya sendiri (sekitar 3 menit, game menutup dan membuka lagi di antara langkah) "
             "dan menyimpan apa yang dilaporkan GPU HP ini, log game, timing, dan gambar kecil beberapa adegan, lalu mengulang "
             "entrance dengan satu pengaturan diubah. Jangan sentuh HP selama berjalan. Kalau aplikasi menutup sendiri, buka lagi: diagnosis lanjut. "
             "Save dan pengaturanmu tidak disentuh; zip berisi gambar kecil game. HP yang panas membuatnya lebih lambat: dinginkan dulu."));
      if (Button(diag_long_ ? T("LONG RUN: ON (about 5 minutes)", "RUN PANJANG: AKTIF (sekitar 5 menit)") : T("LONG RUN: OFF", "RUN PANJANG: MATI"))) diag_long_ = !diag_long_;
      if (Button(T("START THE DIAGNOSTIC RUN", "MULAI DIAGNOSIS"), !TronZipRunning())) diag_confirm_ = false, StartDiag();
      if (Button(T("NOT NOW", "NANTI SAJA"))) diag_confirm_ = false;
    } else {
      if (Button(T("DIAGNOSTIC RUN", "JALANKAN DIAGNOSIS"))) diag_confirm_ = true;
      Note(T("One button for testers: runs a fixed scripted match and saves one report with the GPU's limits, logs, timing and "
             "small pictures, so nothing needs asking back and forth.",
             "Satu tombol untuk tester: menjalankan match terskrip yang tetap dan menyimpan satu laporan berisi batas GPU, log, timing dan "
             "gambar kecil, supaya tidak perlu tanya-jawab bolak-balik."));
    }
    if (!diag_zip_.empty() && !diag_result_.empty())
      Note((std::string(T("The last diagnostic run did NOT complete: ", "Diagnosis terakhir TIDAK selesai: ")) + diag_result_ +
            T(". The zip holds little, but it still says why.", ". Zip berisi sedikit, tapi tetap menjelaskan kenapa.")).c_str());
    if (!diag_zip_.empty() && Button(T("SHARE THE DIAGNOSTIC RUN", "BAGIKAN DIAGNOSIS"))) platform::Share({diag_zip_});
  }
  bool diag_confirm_ = false, diag_long_ = false;
  fs::path diag_zip_;
  std::string diag_result_;  // "" = the route finished; else the failure line (arm_summary.txt says it too)
  uint32_t diag_next_at_ = 0;

  // ---------------------------------------------------------------- Indonesian (Phase 2, distribution)
  // Indonesian comes from the translation file first: the launcher copies the shipped payload into the files
  // folder and hands its path to the game (--wwe2k14_indonesian_strings), so the game files stay untouched and
  // a disc image plays in Indonesian too. The repacked string.pac (src\launcher\indonesian_install.h) is only
  // the fallback, for a build without the payload or a copy that failed: it is built on the phone from the
  // player's own stock file, nothing game-derived ships or downloads, and a stock file that differs from ours
  // still works. The repack's state lives in the game folder itself (string.pac.stock beside string.pac), so a
  // game folder copied or moved carries it.
  std::vector<uint8_t> indonesian_payload_;
  bool indonesian_payload_tried_ = false;
  std::string indonesian_note_;  // the LANGUAGE group's line (a file check; refreshed when the game files change)

  // The APK's translation payload (assets\indonesian_strings.bin, copied by tools\android\build_apk.ps1),
  // read once; empty = this build has none.
  const std::vector<uint8_t>& IndonesianPayload() {
    if (!indonesian_payload_tried_) {
      indonesian_payload_tried_ = true;
      size_t n = 0;
      void* bytes = SDL_LoadFile(indonesian::kPayloadFile, &n);
      if (!bytes)
        if (const char* base = SDL_GetBasePath()) bytes = SDL_LoadFile((std::string(base) + indonesian::kPayloadFile).c_str(), &n);
      if (bytes) indonesian_payload_.assign(static_cast<const uint8_t*>(bytes), static_cast<const uint8_t*>(bytes) + n);
      SDL_free(bytes);
      if (indonesian_payload_.empty()) Log("indonesian: %s not in this build", indonesian::kPayloadFile);
    }
    return indonesian_payload_;
  }

  // Before a play: the translation file the game reads its Indonesian from. The APK's payload is copied to the
  // files folder when it is missing or differs - the game reads
  // it from the host path the launcher passes (--wwe2k14_indonesian_strings), so the game files stay untouched
  // and a disc image works too. "" when this build has no payload, or the copy could not be made.
  std::string IndonesianPayloadPath() {
    const std::vector<uint8_t>& payload = IndonesianPayload();
    if (payload.empty()) return {};
    const fs::path dst = files_ / indonesian::kPayloadFile;
    std::error_code ec;
    if (fs::is_regular_file(dst, ec)) {
      std::ifstream in(dst, std::ios::binary);
      const std::vector<uint8_t> cur((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
      if (cur == payload) return U8(dst);  // already placed
    }
    std::string err;
    if (!indonesian::WriteFileAtomic(dst, payload, err).empty()) {
      Log("indonesian: could not place the translation file (%s)", err.c_str());
      return {};
    }
    Log("[wwe2k14][indonesian] translation file placed (%zu bytes)", payload.size());
    return U8(dst);
  }

  // The extracted game folder the game is about to read (read_path_ when it is one; the folder of a picked
  // default.xex, through its file descriptor; empty for a disc image or when there is none). The install target is
  // <that>/pac/string.pac: in the standard layout that folder is the files root's game/ subfolder (<root>/game), so nothing here names it - read_path_ already follows the move, through the user folder.
  fs::path IndonesianGameRoot() const {
    if (!game_ok_ || game_is_image_ || read_path_.empty()) return {};
    std::error_code ec;
    const fs::path p = fs::u8path(read_path_);
    if (fs::is_directory(p, ec)) return p;
    // A picked file: its folder when it holds the game (a default.xex picked from an extracted folder reaches here
    // as /proc/self/fd/N; read_symlink gives the real file).
    fs::path target = p;
    if (const fs::path link = fs::read_symlink(p, ec); !ec && !link.empty()) target = link;
    if (!fs::is_regular_file(target, ec)) return {};
    const fs::path dir = target.parent_path();
    return fs::is_regular_file(dir / "default.xex", ec) ? dir : fs::path();
  }

  // The LANGUAGE group's line about Indonesian (refreshed when the game files change). With the translation file
  // in this build the line is the same for a disc image and an extracted folder; without it, it is the repack's
  // state in the game folder, as before.
  void RefreshIndonesianNote() {
    indonesian_note_.clear();
    if (!IndonesianPayload().empty()) {
      indonesian_note_ = T("Ready when you press PLAY.", "Siap saat kamu menekan MAIN.");
      return;
    }
    const fs::path root = IndonesianGameRoot();
    if (root.empty()) {
      if (game_ok_ && game_is_image_)
        indonesian_note_ = T("Needs the extracted game folder: your game files are a disc image.",
                              "Butuh folder game hasil ekstrak: file gamemu berupa disc image.");
      return;
    }
    switch (indonesian::Check(root)) {
      case indonesian::State::kInstalled:
        indonesian_note_ = T("Bahasa Indonesia is installed in your game files.", "Bahasa Indonesia sudah terpasang di file game kamu.");
        break;
      case indonesian::State::kNotInstalled:
        indonesian_note_ = T("Installed into your game files when you press PLAY.", "Dipasang ke file game saat kamu menekan MAIN.");
        break;
      case indonesian::State::kNoStringPac:
        indonesian_note_ = T("Your game files have no pac\\string.pac.", "File gamemu tidak punya pac\\string.pac.");
        break;
      case indonesian::State::kNoGameFolder: break;
    }
  }

  // Before a play: the language the game starts with. Indonesian comes from the translation file the launcher
  // places in the files folder and hands to the game (--wwe2k14_indonesian_strings): the game files stay
  // untouched, so a disc image plays in Indonesian too. Only when the file cannot be placed (this build has no
  // payload, or the copy failed) does the old install run: the game folder's string.pac is repacked, which still
  // needs an extracted folder and still refuses a disc image. `run` is the settings this launch takes: a failed
  // install plays in English this time, the saved choice stays Indonesian and the next PLAY tries again.
  void IndonesianBeforePlay(Settings& run, LaunchContext& c) {
    const bool want = run.language == indonesian::kLanguageId;
    static const std::vector<uint8_t> kNoPayload;  // (the stock restore reads no payload)
    if (want) {
      if (const std::string path = IndonesianPayloadPath(); !path.empty()) {
        c.indonesian_strings = path;
        RefreshIndonesianNote();
        return;  // the translation file serves this run: no repack
      }
      // No translation file: the repack is the fallback (an extracted folder only).
      const fs::path root = IndonesianGameRoot();
      if (root.empty()) {  // a disc image (or no game folder): nothing to install into
        run.language = indonesian::kFallbackLanguageId;
        ShowToast(T("Bahasa Indonesia needs the extracted game folder: your game files are a disc image",
                    "Bahasa Indonesia butuh folder game hasil ekstrak: file game kamu masih berupa disc image"), 8000);
        RefreshIndonesianNote();
        return;
      }
      const auto o = indonesian::Ensure(root, IndonesianPayload(), true);
      if (!o.ready) run.language = indonesian::kFallbackLanguageId;
      if (!o.note.empty()) Log("indonesian: %s", o.note.c_str()), ShowToast(o.note, 8000);
      RefreshIndonesianNote();
      return;
    }
    // Anything else picked: the stock file goes back when an install is in place (the repack's restore path).
    const fs::path root = IndonesianGameRoot();
    if (root.empty()) {
      RefreshIndonesianNote();
      return;
    }
    const auto o = indonesian::Ensure(root, kNoPayload, false);
    if (!o.note.empty()) Log("indonesian: %s", o.note.c_str()), ShowToast(o.note, 8000);
    RefreshIndonesianNote();
  }

  void Play(int wm30 = -1) {
    if (mlib_ && mlib_->Busy()) {  // lane 297: the game never converts; PLAY waits for the bar
      ShowToast(T("Your songs are still being converted: PLAY when the bar is done",
              "Lagumu masih dikonversi: MAIN saat bar selesai"),
          5000);
      return;
    }
    StopPreview();  // Lane 297: a song heard in the library does not play into the game
    if (TronsBlock("PLAY", "MAIN")) return;  // Session 98
    if (FolderBlock("PLAY", "MAIN")) return;  // S113 ANDSTORE: never a game on a files folder that is moving or out of reach (it would start a new save)
    if (!game_ok_) {
      GoPage(kGameFiles);
      ShowToast(T("Choose your game files first", "Pilih file game kamu dulu"));
      return;
    }
    const bool skip_precompile = precompile_skip_once_ || skip_precompile_after_card_;
    if (!disk_card_) skip_precompile_after_card_ = false;
    precompile_skip_once_ = false;
    // Session 73: 16 KB memory pages would break the game's memory (phone_check.h PageSizeProblem): say so instead.
    if (const std::string pages = check::PageSizeProblem(Ind()); !pages.empty()) {
      Log("PLAY refused: %s", pages.c_str());
      ShowToast(pages, 10000);
      return;
    }
    // Session 95 (LADDER): a processor the game's build cannot run on says so here; under 200 MB of free storage gives a card first.
    if (const std::string cpu = check::CpuProblem(Ind()); !cpu.empty()) {
      Log("PLAY refused: %s", cpu.c_str());
      ShowToast(cpu, 12000);
      return;
    }
    {
      std::error_code sec;
      const auto space = fs::space(files_, sec);
      if (!sec && space.available < 200ull * 1024 * 1024 && !disk_ok_once_) {
        disk_card_ = true;
        disk_free_mb_ = double(space.available) / (1024.0 * 1024.0);
        Log("ladder: only %.0f MB free: the storage card", disk_free_mb_);
        pending_play_wm30_ = wm30;
        return;
      }
      disk_ok_once_ = false;
    }
    if (stars_job_) return ShowToast(T("Your superstars are being built into the game: PLAY goes on when that is done",
                                     "Superstar kamu sedang dimasukkan ke game: MAIN lanjut saat selesai"));  // Session 101
    if (!stars_skip_once_ && StarsBeforePlay(wm30)) return;  // Session 101 (lane 199): the superstars pack brought up to date first
    if (!skip_precompile && NeedPrecompile()) {  // Session 93: the shader precompile first (no second one with the same key)
      Save();
      StartPrecompile(wm30);
      return;
    }
    LaunchContext c = MakeContext(wm30);
    if (stars_without_once_) c.mods_dir.clear();  // Session 101 (review S1): PLAY WITHOUT THEM = no --wwe2k14_mods_superstars this time
    std::error_code ec;
    if (!s_.driver.empty()) {  // Session 72: the game removes it once it has drawn a few hundred frames
      std::ofstream(DriverTrialPath(), std::ios::trunc) << s_.driver << "\n";
      c.driver_trial = U8(DriverTrialPath());
      // Session 73: asked once, after the first game that gets going with it.
      if (!IdListHas(s_.drivers_ok, s_.driver) && !IdListHas(s_.drivers_bad, s_.driver)) {
        std::ofstream(DriverAskPath(), std::ios::trunc) << s_.driver << "\n";
      }
    }
    SnapshotSaves();  // Session 95 (LADDER)
    {  // Session 95 (LADDER): the boot trial - the game removes this after 600 frames, a quit also removes it
      std::ofstream(BootTrialPath(), std::ios::trunc) << "boot trial " << kVersion << "\n";
      c.boot_trial = U8(BootTrialPath());
    }
    Settings run = s_;
    IndonesianBeforePlay(run, c);  // (the language this launch takes; Indonesian comes from the translation file, the repack is only its fallback)
    std::vector<std::string> args = GameArgs(run, c);
    LogoSlotsBeforeRun(args);  // S113 LOGOSLOTS-F
    Save();
    std::string line;
    for (const auto& a : args) line += " " + a;
    Log("PLAY:%s", line.c_str());
    launch_settings_ = s_;  // the game starts with these settings: APPLY & PLAY goes quiet until one changes again
    platform::TouchChoice t;
    t.mode = s_.touch_mode, t.size = s_.touch_size, t.opacity = s_.touch_opacity, t.vibrate = s_.touch_vibrate,
    t.button_style = s_.touch_button_style;
    RotateLogsForPlay();  // Session 168: the last session steps down before this one starts
    platform::StartGame(args, address_, t);
  }

  // Session 168 (log rotation): the session that just ended steps down to _prev, or aside to
  // crash_* when it did not end cleanly (ladder::Classify reads the quit marker and Android's exit
  // record), so the folder only ever holds the new session, the previous one and the newest three
  // abnormal ones. A precompile, diagnostic or tron run is not a player session: its log goes and
  // _prev stays the last real session. Never while the game is still running.
  void RotateLogsForPlay() {
    if (platform::GameAlive()) return;
    const ladder::RunEnd run = ladder::Classify(logs_, check::AndroidSdkLevel());
    log_rotation::End end = log_rotation::End::kUnknown;
    if (run.kind == ladder::RunEnd::kGood) end = log_rotation::End::kClean;
    else if (run.kind == ladder::RunEnd::kBad || run.kind == ladder::RunEnd::kMemory ||
             run.kind == ladder::RunEnd::kUnknown)
      end = log_rotation::End::kAbnormal;  // no clean ending: crash, force stop, swipe-away
    else if (run.kind == ladder::RunEnd::kPrecompile) end = log_rotation::End::kNotAPlayer;
    if (diag_arm_ended_ || trons_ended_) end = log_rotation::End::kNotAPlayer;
    const auto rotated = log_rotation::RotateForNewSession(logs_, end);
    if (rotated.demoted || rotated.crash_kept || rotated.sessions_deleted)
      Log("logs: rotation before PLAY: %d demoted to _prev, %d kept as crash_*, %d session(s) deleted, %.1f MB freed",
          rotated.demoted, rotated.crash_kept, rotated.sessions_deleted,
          double(rotated.bytes_freed) / 1048576.0);
  }

  void OnEvent(const platform::Event& e) {
    using E = platform::Event;
    switch (e.kind) {
      case E::kGamePicked:
        if (!e.ok) break;
        s_.game_uri = e.a, s_.game_name = e.b;
        Save();
        RefreshGame();
        ShowToast(game_ok_ ? T("Game files ready", "File game siap") : game_error_);
        break;
      case E::kDlcAdded:
        ShowToast(e.a);
        ScanDlc();
        break;
      case E::kDriverImported:
        feed_downloading_.clear();
        Log("driver import: %s %s", e.ok ? "ok" : "failed", e.a.c_str());
        ScanDrivers();
        if (e.ok && FindUserDriver(kUserDriverPrefix + e.b)) s_.driver = kUserDriverPrefix + e.b, Save();
        if (!e.a.empty()) ShowToast(e.a);
        break;
      case E::kDriverFeed: {
        // v0.6.0 (driver packs): one repo answered. The offers come from that repo's sources only, so the
        // 710/720 pick (StevenMXZ) and the Qualcomm branch (891 for 8xx, 886 for 7xx) stay as asked.
        std::string repo;
        const std::string prefix = "https://api.github.com/repos/";
        if (e.b.rfind(prefix, 0) == 0) {
          const std::string rest = e.b.substr(prefix.size());
          const size_t first = rest.find('/');
          const size_t second = first == std::string::npos ? std::string::npos : rest.find('/', first + 1);
          repo = rest.substr(0, second == std::string::npos ? rest.size() : second);
        }
        std::vector<driver_feed::FeedSource> sources;
        for (const auto& s : feed_sources_)
          if (repo == s.repo) sources.push_back(s);
        if (e.ok) {
          for (auto& o : driver_feed::OffersFromReleases(e.a, sources)) {
            bool seen = false;
            for (const auto& old : feed_offers_)
              if (old.url == o.url) seen = true;
            if (!seen) feed_offers_.push_back(std::move(o));
          }
          Log("driver feed: %s answered (%d packs offered)", repo.c_str(), int(feed_offers_.size()));
        } else {
          Log("driver feed: %s did not answer", repo.c_str());
          ShowToast(T("GitHub did not answer the driver check; try again", "GitHub tidak menjawab pemeriksaan driver; coba lagi"));
        }
        if (feed_pending_ > 0) --feed_pending_;
        break;
      }
      case E::kSavesImported:
        ScanSaves();
        ModsReadAgain();  // S112 LAUNCHOPT: the imported save's logos are read at the next MODS draw
        if (!e.a.empty()) ShowToast(e.a);
        break;
      case E::kSavesExported:
      case E::kMessage:
        if (!e.a.empty()) ShowToast(e.a);
        break;
      case E::kUpdate:
        update_ = e.update;
        Log("update check: state %d %s %s", int(update_.state), update_.tag.c_str(), update_.error.c_str());
        if (update_.state == launcher::UpdateInfo::kLatest) platform::ClearUpdate();  // up to date: the downloaded APK goes
        if (update_.state == launcher::UpdateInfo::kAvailable)
        ShowToast(T("A newer release is out: see Logs and updates", "Rilis yang lebih baru sudah keluar: lihat Log dan update"));
        break;
      case E::kUpdateProgress: {  // Session 81
        unsigned long long d = 0, t = 0;
        if (std::sscanf(e.a.c_str(), "%llu %llu", &d, &t) == 2) up_done_ = d, up_total_ = t;
        break;
      }
      case E::kUpdateDownloaded:
        up_stage_ = e.ok ? 2 : 0;
        up_error_ = e.ok ? std::string() : e.a;
        Log("update: download %s %s", e.ok ? "finished and checked" : "FAILED:", e.a.c_str());
        if (e.ok) ShowToast(T("The update is ready: see Logs and updates", "Update sudah siap: lihat Log dan update"));
        break;
      case E::kBack: Back(); break;
      case E::kSongsAdded:  // Lane 286 (custom music)
      case E::kTextEntered:
        if (e.kind == E::kTextEntered && e.b.rfind("tron", 0) == 0) OnTronText(e);  // S114 TRONSPHONE: "tronsearch" / "tronname:N"
        else MusicEvent(e);
        break;
      case E::kVideoPicked: OnTronVideoPicked(e); break;  // S114 TRONSPHONE (MODS > TRONS)
      case E::kTronZipPicked:  // Session 98 (IMPORT TRON PREVIEWS)
        if (e.ok) StartTronZipImport(e.a, e.b);
        break;
      case E::kUserFolder:  // S113 ANDSTORE: a change of the player's files folder ended (changed or not): every path is read again
        folder_busy_ = false;
        ReloadUserFolder();
        if (!e.a.empty()) ShowToast(e.a, 10000);
        break;
      case E::kLogosPicked:  // S113 ANDLOGO: pictures copied into the staging folder (or not: a says why)
        if (!e.a.empty()) ShowToast(e.a, 6000);
        LogoScanPicks();
        break;
    }
  }

  void ShowToast(const std::string& text, uint64_t ms = 4000) {
    toast_ = text;
    toast_until_ = SDL_GetTicks() + ms;
    Log("note: %s", text.c_str());
  }
  void Toast(ImVec2 size) {
    if (toast_.empty() || SDL_GetTicks() > toast_until_) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float wrap = std::min(size.x - D(48), D(520));
    const ImVec2 ts = ImGui::CalcTextSize(toast_.c_str(), nullptr, false, wrap);
    const ImVec2 p((size.x - ts.x) / 2, safe_max_.y - ts.y - D(110));
    dl->AddRectFilled(ImVec2(p.x - D(16), p.y - D(12)), ImVec2(p.x + ts.x + D(16), p.y + ts.y + D(12)),
                      IM_COL32(10, 10, 12, 235));
    dl->AddRect(ImVec2(p.x - D(16), p.y - D(12)), ImVec2(p.x + ts.x + D(16), p.y + ts.y + D(12)), kMenuRed, 0, 0, D(1.5f));
    dl->AddText(nullptr, 0, p, IM_COL32_WHITE, toast_.c_str(), nullptr, wrap);
  }

 public:
  ImFont* menu_font_ = nullptr;

 private:
  SDL_Window* window_;
  SDL_Renderer* renderer_;
  float ui_;
  TestSteps test_;
  fs::path files_;
  fs::path logs_;  // the logs folder: logs/ under the data root
  platform::UserFolder uf_;            // S113 ANDSTORE: the player's files folder (mods, DLC, game, saves): ReloadUserFolder
  bool folder_busy_ = false;           // S113 ANDSTORE: a ChangeUserFolder has not answered yet
  std::string last_run_;               // Session 73: the last game run's end in plain words, empty when normal

  // ---------------------------------------------------------------- Session 95 (LADDER): history, SAFE MODE, the cards
  ladder::RungState rung_;
  ladder::Advice advice_;
  std::string settings_hash_;
  double fps_advice_ = 0;  // the last run's mean fps when it ran under 52 at 60 FPS (0 = no card)
  bool safe_dismissed_ = false, early_dismissed_ = false, memory_dismissed_ = false, fps_dismissed_ = false;
  bool diag_arm_ended_ = false;
  bool disk_card_ = false, disk_ok_once_ = false;
  bool skip_precompile_after_card_ = false;  // the resume Play was stopped by the storage card: PLAY ANYWAY goes on without a second precompile
  double disk_free_mb_ = 0;
  int pending_play_wm30_ = -1;

  fs::path HistoryPath() const { return logs_ / "run_history.txt"; }
  fs::path RungPath() const { return files_ / "rung.txt"; }
  fs::path BootTrialPath() const { return logs_ / "boot_trial.txt"; }

  // The settings the game gets, without the SAFE MODE step: a change starts the history clean.
  std::string SettingsHash() {
    LaunchContext c = MakeContext(-1);
    c.rung = 0;
    std::string all;
    for (const auto& a : GameArgs(s_, c)) all += a + "\n";
    return ladder::Hash(all);
  }

  void LadderStart() {
    std::error_code ec;
    rung_ = ladder::ReadRung(RungPath(), kVersion, s_.driver);
    const bool trial_left = fs::exists(BootTrialPath(), ec);
    if (trial_left) {
      fs::remove(BootTrialPath(), ec);
      Log("ladder: the boot trial file was still there: the last game never reached 600 frames and was not quit by the player");
    }
    settings_hash_ = SettingsHash();
    const ladder::RunEnd run = ladder::Classify(logs_, check::AndroidSdkLevel());
    static const char* const kKinds[] = {"none", "good", "bad", "memory", "unknown", "precompile"};
    Log("ladder: last run %s %s (key %s, played %d, %.0f s after the first frame, trial %d), safe mode step %d", kKinds[run.kind],
        run.name.c_str(), run.key.c_str(), int(run.played), run.play_seconds, int(trial_left), rung_.rung);
    // The step that was in force during that run is the one in the rung file now (the launcher does not change it between).
    // Not recorded: a diagnostic arm (other flags, 40 s long), and a run that ended before an app update (it belongs to the old version).
    std::string seen_version;
    {
      std::ifstream sv(files_ / "last_seen_version.txt");
      std::getline(sv, seen_version);
    }
    const bool before_update = !seen_version.empty() && seen_version != kVersion;
    if (diag_arm_ended_ || trons_ended_ || before_update)
      Log("ladder: last run not recorded (%s)", diag_arm_ended_ ? "diagnostic arm" : trons_ended_ ? "tron previews run" : "it ended before the app update");
    else if (ladder::Record(HistoryPath(), run, kVersion, s_.driver, settings_hash_, rung_.rung)) Log("ladder: run recorded in run_history.txt");
    std::ofstream(files_ / "last_seen_version.txt", std::ios::trunc) << kVersion << '\n';
    advice_ = ladder::Decide(ladder::ReadHistory(HistoryPath()), kVersion, s_.driver, settings_hash_, rung_.rung);
    // The advice from the last run's frame times (frames_NNN.csv, the newest log's number).
    fps_advice_ = 0;
    if (run.kind == ladder::RunEnd::kGood && s_.frame_rate == 1 && s_.fps_lock == 0 && rung_.rung == 0) {
      const std::string num = ladder::NewestLogNumber(logs_);
      const double fps = ladder::MeanFps(logs_ / fs::u8path("frames_" + num + ".csv"));
      if (fps > 0 && fps < 52) fps_advice_ = fps;
    }
    Log("ladder: bad in a row %d, safe next %d, memory card %d, early card '%s', fps advice %.1f", advice_.bad_in_row, advice_.safe_next,
        int(advice_.memory_card), advice_.early_key.c_str(), fps_advice_);
  }

  void SetRung(int next) {
    rung_.rung = next;
    ladder::WriteRung(RungPath(), rung_, kVersion, s_.driver);
    Log("ladder: SAFE MODE step %d (%s)", next, ladder::RungWords(next));
    advice_ = ladder::Decide(ladder::ReadHistory(HistoryPath()), kVersion, s_.driver, settings_hash_, rung_.rung);
  }
  void SafeModeOff() {
    rung_ = ladder::RungState();
    std::error_code ec;
    fs::remove(RungPath(), ec);
    Log("ladder: SAFE MODE off");
    advice_ = ladder::Decide(ladder::ReadHistory(HistoryPath()), kVersion, s_.driver, settings_hash_, 0);
  }

  void SafeModeHelpUi() {
    GroupTitle(T("SAFE MODE", "MODE AMAN"));
    if (rung_.rung > 0) {
      ImGui::TextColored(kBad, T("On: step %d - %s", "Aktif: langkah %d - %s"), rung_.rung, ladder::RungWords(rung_.rung, Ind()));
      if (Button(T("TURN SAFE MODE OFF", "MATIKAN MODE AMAN"))) SafeModeOff();
      if (rung_.rung < ladder::kMaxRung - 1 && Button(T("NEXT STEP", "LANGKAH BERIKUTNYA"))) SetRung(rung_.rung + 1);
    } else {
      Note(T("If the game keeps crashing or freezing, this turns on safer graphics, one step at a time. The launcher offers it by itself "
             "after two failed runs in a row.",
             "Kalau game terus crash atau macet, ini menyalakan grafis yang lebih aman, satu langkah demi satu langkah. Launcher "
             "menawarkannya sendiri setelah dua run gagal berturut-turut."));
      if (Button(T("TRY SAFE MODE (STEP 1)", "COBA MODE AMAN (LANGKAH 1)"))) SetRung(1);
    }
  }

  enum class Card { kNone, kDisk, kSafe, kEarly, kMemory, kFps, kStars };
  Card CurrentCard() const {
    if (stars_card_) return Card::kStars;  // Session 101
    if (disk_card_) return Card::kDisk;
    if (advice_.safe_next > 0 && !safe_dismissed_) return Card::kSafe;
    if (!advice_.early_key.empty() && !early_dismissed_) return Card::kEarly;
    if (advice_.memory_card && !memory_dismissed_) return Card::kMemory;
    if (fps_advice_ > 0 && !fps_dismissed_) return Card::kFps;
    return Card::kNone;
  }

  void DrawCard(ImVec2 size) {
    const Card card = CurrentCard();
    if (card == Card::kNone) return;
    const float w = std::min(size.x - D(32), D(520));
    ImGui::SetNextWindowPos(ImVec2(size.x / 2, size.y / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(w, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(D(16), D(12)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, D(1.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.051f, 0.051f, 0.051f, 0.98f));  // #0D0D0D
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.839f, 0.0f, 0.0f, 1.0f));        // #D60000 rule round the card
    ImGui::Begin("##card", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    char text[512];
    switch (card) {
      case Card::kStars:  // Session 101 (lane 199)
        GroupTitle(T("YOUR SUPERSTARS", "SUPERSTAR KAMU"));
        if (stars_job_) {
          Note((stars_why_ + std::string(T(" Building them into the game from your own files...", " Memasukkan mereka ke game dari file kamu sendiri..."))).c_str());
          std::string ph;
          {
            std::lock_guard<std::mutex> lk(stars_job_->m);
            ph = stars_job_->phase;
          }
          ImGui::ProgressBar(stars_job_->frac.load(), ImVec2(-1, 0), ph.empty() ? T("Starting...", "Memulai...") : ph.c_str());
        } else {
          Note((std::string(T("Your superstars could not be built into the game: ", "Superstar kamu tidak bisa dimasukkan ke game: ")) + stars_fail_ +
                T(". Open the SUPERSTAR IMPORTER (MODS) to fix it, or play without them this time.",
                  ". Buka SUPERSTAR IMPORTER (MOD) untuk memperbaikinya, atau main tanpa mereka kali ini.")).c_str());
          if (Button(T("PLAY WITHOUT THEM", "MAIN TANPA MEREKA"))) {
            stars_card_ = false, stars_fail_.clear();
            stars_skip_once_ = stars_without_once_ = true;  // (review S1: the old pack must not load either)
            Play(stars_wm30_);
            stars_skip_once_ = stars_without_once_ = false;
          }
          if (Button(T("CANCEL", "BATAL"))) stars_card_ = false, stars_fail_.clear();
        }
        break;
      case Card::kDisk:
        GroupTitle(T("LOW STORAGE", "PENYIMPANAN RENDAH"));
        std::snprintf(text, sizeof(text), T("Only %.0f MB is free on this phone. The game needs room for its saves and shader cache; it may fail to save or to start.",
                                            "Hanya %.0f MB yang tersisa di HP ini. Game butuh ruang untuk save dan shader cache; game bisa gagal menyimpan atau memulai."), disk_free_mb_);
        Note(text);
        if (Button(T("PLAY ANYWAY", "TETAP MAIN"))) disk_card_ = false, disk_ok_once_ = true, Play(pending_play_wm30_);
        if (Button("OK")) disk_card_ = false, skip_precompile_after_card_ = false;
        break;
      case Card::kSafe:
        GroupTitle(T("SAFE MODE", "MODE AMAN"));
        if (advice_.safe_next >= ladder::kMaxRung) {
          Note(T("The game has failed again with every safe step on. There is no further step built in. Sharing the report lets the cause be found.",
               "Game gagal lagi dengan semua langkah aman aktif. Tidak ada langkah lanjutan. Membagikan laporan memungkinkan penyebabnya ditemukan."));
          if (Button(T("SHARE THE REPORT", "BAGIKAN LAPORAN"))) ShareLogs(), safe_dismissed_ = true;
        } else {
          std::snprintf(text, sizeof(text),
                        T("The last two game runs ended badly (a crash, a freeze or a black picture). Safe mode step %d: %s.",
                          "Dua run game terakhir berakhir buruk (crash, macet, atau gambar hitam). Langkah mode aman %d: %s."),
                        advice_.safe_next, ladder::RungWords(advice_.safe_next, Ind()));
          Note(text);
          if (Button(T("TURN IT ON", "NYALAKAN"))) SetRung(advice_.safe_next);
        }
        if (Button(T("NOT NOW", "NANTI SAJA"))) safe_dismissed_ = true;
        break;
      case Card::kEarly:
        GroupTitle(T("YOUR LAST GAME", "GAME TERAKHIR KAMU"));
        Note(T("You left the game soon after it started. Did the picture look right?",
             "Kamu meninggalkan game tidak lama setelah dimulai. Apakah gambarnya terlihat benar?"));
        if (Button(T("YES, IT LOOKED RIGHT", "YA, TERLIHAT BENAR"))) {
          ladder::AnswerEarly(HistoryPath(), advice_.early_key, false);
          early_dismissed_ = true;
          Log("ladder: the player said the picture looked right");
        }
        if (Button(T("NO, IT LOOKED WRONG", "TIDAK, TERLIHAT SALAH"))) {
          ladder::AnswerEarly(HistoryPath(), advice_.early_key, true);
          early_dismissed_ = true;
          Log("ladder: the player said the picture looked wrong (counts as a named bad end)");
          advice_ = ladder::Decide(ladder::ReadHistory(HistoryPath()), kVersion, s_.driver, settings_hash_, rung_.rung);
        }
        break;
      case Card::kMemory:
        GroupTitle(T("LOW MEMORY", "MEMORI RENDAH"));
        Note(T("Android closed the game twice in a row for lack of memory while you were playing. Shadows off and the crowd at 30% use less. "
               "A lower resolution uses less still, but it rebuilds the shader cache (up to 10 minutes).",
               "Android menutup game dua kali berturut-turut karena kekurangan memori saat kamu bermain. Bayangan mati dan penonton 30% memakai lebih sedikit. "
               "Resolusi lebih rendah memakai lebih sedikit lagi, tapi membangun ulang shader cache (sampai 10 menit)."));
        if (Button(T("SHADOWS OFF, CROWD 30%", "BAYANGAN MATI, PENONTON 30%"))) {
          s_.shadows = false;
          s_.crowd_density = std::min(s_.crowd_density, 30);
          Save();
          Log("ladder: memory card applied: shadows off, crowd 30");
          memory_dismissed_ = true;
          settings_hash_ = SettingsHash();
          advice_ = ladder::Decide(ladder::ReadHistory(HistoryPath()), kVersion, s_.driver, settings_hash_, rung_.rung);
        }
        if (Button(T("NOT NOW", "NANTI SAJA"))) memory_dismissed_ = true;
        break;
      case Card::kFps:
        GroupTitle(T("PERFORMANCE", "PERFORMA"));
        std::snprintf(text, sizeof(text), T("The last game ran at about %.0f fps. Locking to 30 FPS runs smoother on a phone that cannot hold 60.",
                                            "Game terakhir berjalan sekitar %.0f fps. Mengunci ke 30 FPS berjalan lebih mulus di HP yang tidak bisa menahan 60."), fps_advice_);
        Note(text);
        if (Button(T("LOCK TO 30 FPS", "KUNCI KE 30 FPS"))) {
          s_.fps_lock = 30;
          Save();
          Log("ladder: fps card applied: FPS lock 30");
          fps_advice_ = 0;
          settings_hash_ = SettingsHash();
          advice_ = ladder::Decide(ladder::ReadHistory(HistoryPath()), kVersion, s_.driver, settings_hash_, rung_.rung);
        }
        if (Button(T("NOT NOW", "NANTI SAJA"))) fps_dismissed_ = true;
        break;
      default: break;
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
  }
  std::vector<check::Line> check_;     // Session 73: CHECK THIS PHONE's results
  // v0.6.0 (driver packs, ARMSX2): the offered packs for this phone's GPU, fetched from the driver projects'
  // GitHub releases on demand; the phone's own driver stays the default and a pack is opt-in.
  std::vector<driver_feed::Offer> feed_offers_;
  std::vector<driver_feed::FeedSource> feed_sources_;  // the sources the last check asked
  int feed_pending_ = 0;             // answers still to come (0 = not checking)
  bool feed_checked_ = false;        // a check has run this session
  std::string feed_downloading_;     // the pack downloading now (its file name), "" = none
  std::string gpu_name_;             // this phone's GPU, from CHECK THIS PHONE ("" = not read yet)
  std::ofstream log_;
  std::mutex log_mu_;                   // S105 A10
  std::thread thr_cpu_;                 // S105 A10: mob_thread_cpu (not on the Windows test build)
  std::mutex thr_mu_;
  std::condition_variable thr_cv_;
  bool thr_stop_ = false;
  std::atomic<bool> backgrounded_{false};  // S105 A10: no threads: lines while paused
  Settings s_;
  Settings launch_settings_;  // the settings this launch started with (Start): APPLY & PLAY compares against them
  // Session 95: the crowd before the QUALITY row's tier-1 preset moved it (-1 = the preset moved nothing).
  // Leaving the tier gives it back if the slider still shows what the preset wrote, so clicking through
  // RATA TANAH or LOW leaves no value behind.
  int low_prev_crowd_ = -1;
  void LeaveLow(int tier) {
    if (s_.quality_tier == 1 && low_prev_crowd_ >= 0 &&
        (s_.crowd_density == kLowStartCrowd || s_.crowd_density == kLowPresetCrowd ||
         s_.crowd_density == kRataTanahPresetCrowd)) {
      s_.crowd_density = low_prev_crowd_;
      Log("settings: LOW left: crowd back to %d%%", s_.crowd_density);
    }
    low_prev_crowd_ = -1;
    s_.quality_tier = tier;
    Save();
  }
  Page page_ = kHome;
  bool landscape_ = false, scroll_reset_ = true;
  ImVec2 safe_min_, safe_max_;
  bool drag_cancelled_ = false, slider_active_ = false;
  kinetic::WindowScroll scroll_;  // S112 SCROLLFEEL: the page's finger drag and fling (TouchScroll)
  kinetic::WindowScroll notes_scroll_, log_scroll_;  // the update-notes box and the log viewer scroll by finger on their own
  uint64_t last_back_ = 0;

  std::string read_path_, address_, game_error_;
  bool game_ok_ = false, game_from_usb_ = false;
  bool game_is_image_ = false;  // the game files are a disc image (read with them, RefreshGame)
  launcher::GameFiles files_reader_;

  launcher::GameFont gfont_;
  Texture gfont_tex_;
  bool font_tried_ = false;
  std::vector<uint8_t> logo_px_;
  int logo_w_ = 0, logo_h_ = 0;
  bool logo_tried_ = false;
  Texture logo_, bg_;
  struct Band {
    Texture tex;
    int x = 0, y = 0;
    std::array<float, 8> key{};
    bool made = false;
  };
  Band bands_[kBandSlots];

  bool save_exists_ = false;
  uintmax_t save_bytes_ = 0;
  int save_files_ = 0;
  std::vector<bool> driver_bundled_;  // per kDrivers entry, looked up once (Start)
  std::vector<UserDriver> user_drivers_;
  std::vector<wwe2k14::dlc::Pack> packs_;
  std::vector<std::string> pack_names_;
  bool dlc_scanned_ = false;
  wwe2k14::wm30list::Catalogue wm30_;
  int wm30_pick_ = -1;
  bool resume_play_ = false, precompile_skip_once_ = false;  // Session 93: the PLAY a finished precompile goes on with
  bool resume_skip_precompile_ = false;  // v0.6.0: that resumed PLAY skips the precompile it just finished; a restart's PLAY does not
  int resume_wm30_ = -1, resume_frames_ = 0;
  launcher::UpdateInfo update_;
  bool log_view_on_ = false;  // the launcher log is shown (HELP > PROBLEM REPORTS)
  std::string log_view_;      // the log's tail, read when the viewer opens
  int up_stage_ = 0;  // Session 81: 0 offer, 1 downloading, 2 downloaded and checked (INSTALL)
  unsigned long long up_done_ = 0, up_total_ = 0;
  std::string up_error_;
  std::string toast_;
  uint64_t toast_until_ = 0;
};

void ApplyStyle(float ui) {
  ImGuiStyle& st = ImGui::GetStyle();
  ImGui::StyleColorsDark();
  st.WindowRounding = 0, st.FrameRounding = 0, st.GrabRounding = 0, st.ChildRounding = 0, st.PopupRounding = 0;
  st.FramePadding = ImVec2(12, 10), st.ItemSpacing = ImVec2(10, 8), st.WindowPadding = ImVec2(16, 14);
  st.ScrollbarSize = 4;
  ImVec4* c = st.Colors;
  c[ImGuiCol_WindowBg] = ImVec4(0.051f, 0.051f, 0.051f, 1);  // #0D0D0D, panel black
  c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_FrameBg] = ImVec4(0.071f, 0.071f, 0.075f, 0.95f);  // #121213, menu black
  c[ImGuiCol_FrameBgActive] = ImVec4(0.09f, 0.09f, 0.098f, 1);  // #171719
  c[ImGuiCol_SliderGrab] = ImVec4(0.941f, 0.631f, 0.0f, 1);     // #F0A100, gold fill
  c[ImGuiCol_SliderGrabActive] = ImVec4(1.0f, 0.75f, 0.16f, 1);
  c[ImGuiCol_Button] = ImVec4(0.796f, 0.004f, 0.0f, 1);  // #CB0100, menu red
  c[ImGuiCol_ButtonHovered] = ImVec4(0.796f, 0.004f, 0.0f, 1);  // touch: no hover colour
  c[ImGuiCol_ButtonActive] = ImVec4(0.906f, 0.0f, 0.0f, 1);     // #E70000, header red
  c[ImGuiCol_CheckMark] = ImVec4(0.776f, 0.0f, 0.094f, 1);      // #C60018, check red
  c[ImGuiCol_PlotHistogram] = ImVec4(0.941f, 0.631f, 0.0f, 1);  // progress bars: gold, not blue
  c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_ScrollbarGrab] = ImVec4(0.322f, 0.157f, 0.549f, 1);  // #52288C, the game's purple scrollbar thumb
  c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.40f, 0.20f, 0.65f, 1);
  c[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.40f, 0.20f, 0.65f, 1);
  c[ImGuiCol_NavCursor] = ImVec4(1, 1, 1, 0.8f);
  st.ScaleAllSizes(ui);
}

// The text face: the phone's Roboto / Windows' Segoe UI; the menu fallback (no game files yet): a heavy face.
void LoadFonts(ImGuiIO& io, float ui, App& app) {
  static constexpr const char* kText[] = {"/system/fonts/Roboto-Regular.ttf", "/system/fonts/NotoSans-Regular.ttf",
                                          "C:/Windows/Fonts/segoeui.ttf"};
  static constexpr const char* kMenu[] = {"/system/fonts/Roboto-Black.ttf", "/system/fonts/Roboto-Bold.ttf",
                                          "C:/Windows/Fonts/ariblk.ttf"};
  std::error_code ec;
  ImFont* text = nullptr;
  for (const char* f : kText)
    if (!text && fs::exists(f, ec)) text = io.Fonts->AddFontFromFileTTF(f, 18.0f * ui);
  if (!text) io.Fonts->AddFontDefault();
  for (const char* f : kMenu)
    if (!app.menu_font_ && fs::exists(f, ec)) app.menu_font_ = io.Fonts->AddFontFromFileTTF(f, 18.0f * ui);
  ImGui::GetStyle().FontSizeBase = 18.0f * ui;
}

TestSteps ParseTest(int argc, char** argv, int& win_w, int& win_h, float& scale) {
  TestSteps t;
  for (int i = 1; i + 1 < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--check") t.check = true;
    else if (a == "--page") t.page = std::atoi(argv[++i]);
    else if (a == "--shot") t.shot = argv[++i];
    else if (a == "--frames") t.frames = std::max(1, std::atoi(argv[++i]));
    else if (a == "--scroll") t.scroll = float(std::atof(argv[++i]));
    else if (a == "--select") t.select = std::atoi(argv[++i]);
    else if (a == "--music-play") t.music_play = std::atoi(argv[++i]);
    else if (a == "--mods-cat") t.mods_cat = std::atoi(argv[++i]);
    else if (a == "--music-busy") t.music_busy = true;
    else if (a == "--window") std::sscanf(argv[++i], "%dx%d", &win_w, &win_h);
    else if (a == "--scale") scale = float(std::atof(argv[++i]));
    else if (a == "--tap") std::sscanf(argv[++i], "%f,%f", &t.tap_x, &t.tap_y);
    else if (a == "--quit-ms") t.quit_ms = std::atoi(argv[++i]);
    else if (a == "--import-trons") t.import_trons = argv[++i];  // Session 98
  }
  for (int i = 1; i < argc; ++i) {  // flags without a value (the loop above misses one given last)
    const std::string a = argv[i];
    if (a == "--share-test") t.share = true;
    else if (a == "--diag-run") t.diag_run = true;
    else if (a == "--check") t.check = true;
  }
  return t;
}

// Session 72: how the launcher draws, in its log (players share it from LOGS AND UPDATES): per ~10 s of drawing, the
// frames, their rate while drawing (the screen's refresh rate when all is well) and a frame's own work before the
// wait for the screen; a frame whose work takes over 50 ms gets a line of its own.
struct DrawStats {
  int frames = 0, slow_lines = 0;
  double work_ms = 0, worst_ms = 0, total_ms = 0;
  uint64_t start_ns = 0;
  void Add(App& app, double work, double total) {
    const uint64_t now = SDL_GetTicksNS();
    if (!frames) start_ns = now;
    ++frames, work_ms += work, total_ms += total, worst_ms = std::max(worst_ms, work);
    if (work > 50 && slow_lines < 40) ++slow_lines, app.Log("slow frame: %.0f ms (%s)", work, app.PageName());
    if (now - start_ns >= 10'000'000'000ull) Flush(app);
  }
  void Flush(App& app) {
    if (!frames) return;
    app.Log("drawing: %d frames in %.1f s, %.0f fps while drawing; a frame's work %.2f ms on average, %.1f ms at most",
            frames, double(SDL_GetTicksNS() - start_ns) / 1e9, total_ms > 0 ? frames * 1000.0 / total_ms : 0.0,
            work_ms / frames, worst_ms);
    frames = 0, work_ms = worst_ms = total_ms = 0;
  }
};

bool SaveShot(SDL_Renderer* r, const std::string& path) {
  SDL_Surface* s = SDL_RenderReadPixels(r, nullptr);
  if (!s) return false;
  const bool ok = SDL_SavePNG(s, path.c_str());
  SDL_DestroySurface(s);
  return ok;
}

}  // namespace mlauncher

int main(int argc, char** argv) {
  using namespace mlauncher;
  SDL_SetHint(SDL_HINT_ORIENTATIONS, "Portrait LandscapeLeft LandscapeRight");  // the launcher turns with the phone
  SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");  // Back = our page back (LauncherActivity also sends it)
#if defined(__ANDROID__)
  // S105 A10: SDL 3.5.0 (our pin 8bf3b72) busy-loops SDL_WaitEvent on Android: every pass pushes a poll sentinel whose add posts a
  // lifecycle WAKE that the next pump takes at once, so the wait below never blocks and SDLThread sat at one full core even on an idle
  // launcher page. Upstream libsdl-org/SDL #16713, fixed by commit 8dc8694 (after our pin). Sentinel off = the wait blocks.
  // Drop this when the SDL pin passes 8dc8694. (Note docs\research\s105\A10b.md.)
  // (A pad open: the wait below is 50 ms, see the loop.)
  SDL_SetHint(SDL_HINT_POLL_SENTINEL, "0");
#endif
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
    SDL_Log("wwe2k14 launcher: SDL_Init failed: %s", SDL_GetError());
    return 1;
  }
  platform::Init(argc, argv);
  int win_w = 720, win_h = 1584;  // PC test: half the Find X8 Ultra's 1440 x 3168
  float scale = 0;
  TestSteps test = ParseTest(argc, argv, win_w, win_h, scale);
#ifdef __ANDROID__
  // Not full screen: the phone's own bars stay (in immersive full screen the first Back swipe only shows them, a
  // likely cause of Jarrod's two-Back report, unconfirmed); the layout keeps to the safe area.
  const SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#else
  const SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | (test.shot.empty() && !test.share ? 0 : SDL_WINDOW_HIDDEN);
#endif
  SDL_Window* window = SDL_CreateWindow("WWE 2K14", win_w, win_h, flags);
  SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
  if (!renderer) {
    SDL_Log("wwe2k14 launcher: no window / renderer: %s", SDL_GetError());
    return 1;
  }
  SDL_SetRenderVSync(renderer, 1);

  // The UI scale in ImGui's units: the screen's density (a 560 dpi phone: 3.5) over what SDL already scales.
  int pw = 0, ph = 0, ww = 0, wh = 0;
  SDL_GetWindowSizeInPixels(window, &pw, &ph);
  SDL_GetWindowSize(window, &ww, &wh);
  float ui = scale > 0 ? scale : SDL_GetWindowDisplayScale(window) / (ww > 0 ? float(pw) / float(ww) : 1.f);
  if (!(ui > 0.5f && ui < 8)) ui = 1;

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_NavEnableKeyboard;
  ApplyStyle(ui);
  App app(window, renderer, ui);
  LoadFonts(io, ui, app);
  ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
  ImGui_ImplSDLRenderer3_Init(renderer);
  app.Start(test);
  app.Log("renderer: %s, %d x %d pixels", SDL_GetRendererName(renderer), pw, ph);

  bool running = !test.share;  // --share-test: Start made the zip; nothing to draw
  int frame = 0;
  // Session 72 (players: "the launcher runs at about 15 fps"): it drew one frame per batch of input, else one every
  // 100 ms, while ImGui spreads a tap over three frames (finger position, down, up: imgui.cpp's input trickling), so
  // a tap's page came 200-300 ms late and the sidebar slid at ~10 fps; and it drew 10 frames a second doing nothing.
  // Now: after input it draws at the screen's rate until ImGui has used it all and the page has settled
  // (kSettleFrames), then sleeps until the next event (SDL wakes on touch, keys, the activity's events; a note at the
  // bottom wakes it when it goes).
  constexpr int kSettleFrames = 6;
  int settle = kSettleFrames;
  DrawStats stats;
  int drawn = 0;
  while (running) {
    SDL_Event e;
    if (test.tap_x >= 0 && drawn == 3) {  // the PC test's tap, as a phone's touch arrives (SDL_TOUCH_MOUSEID)
      SDL_Event m{};
      m.type = SDL_EVENT_MOUSE_MOTION, m.motion.windowID = SDL_GetWindowID(window), m.motion.which = SDL_TOUCH_MOUSEID;
      m.motion.x = test.tap_x, m.motion.y = test.tap_y;
      SDL_PushEvent(&m);
      SDL_Event b{};
      b.type = SDL_EVENT_MOUSE_BUTTON_DOWN, b.button.windowID = m.motion.windowID, b.button.which = SDL_TOUCH_MOUSEID;
      b.button.button = SDL_BUTTON_LEFT, b.button.down = true, b.button.clicks = 1, b.button.x = test.tap_x, b.button.y = test.tap_y;
      SDL_PushEvent(&b);
      b.type = SDL_EVENT_MOUSE_BUTTON_UP, b.button.down = false;
      SDL_PushEvent(&b);
      app.Log("test: tap at %.0f, %.0f", test.tap_x, test.tap_y);
    }
    if (test.quit_ms && SDL_GetTicks() >= uint64_t(test.quit_ms)) break;
    if (app.Busy()) settle = std::max(settle, 2);
    int wait = app.IdleWaitMs();
    if (test.quit_ms) wait = int(std::clamp<int64_t>(int64_t(test.quit_ms) - int64_t(SDL_GetTicks()), 1, wait < 0 ? INT32_MAX : wait));
    // S105 A10 (review F3): SDL reads a HIDAPI pad only inside a pump, so an idle launcher with a pad open wakes every 50 ms (desktop SDL's own
    // poll interval) or the pad's first press is missed. No pad: the wait stays -1 (the sentinel hint makes it block).
    if (SDL_HasGamepad() && (wait < 0 || wait > 50)) wait = 50;
    const bool got = (!test.shot.empty() || settle > 0) ? SDL_PollEvent(&e) : SDL_WaitEventTimeout(&e, wait);
    if (!got && settle > 0) --settle;
    if (got) {
      settle = kSettleFrames;
      do {
        ImGui_ImplSDL3_ProcessEvent(&e);
        if (e.type == SDL_EVENT_QUIT) running = false;
        else if (e.type == SDL_EVENT_KEY_DOWN && (e.key.key == SDLK_AC_BACK || e.key.key == SDLK_ESCAPE)) app.Back();
        else if (e.type == SDL_EVENT_DID_ENTER_FOREGROUND) app.OnForeground();
        else if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED) app.Revisit();  // S112 LAUNCHOPT: what another window / process wrote
        else if (e.type == SDL_EVENT_WILL_ENTER_BACKGROUND) app.OnBackground();  // lane 297: a preview does not play on in the background
        else if (e.type == SDL_EVENT_RENDER_DEVICE_RESET) {
          ImGui_ImplSDLRenderer3_DestroyDeviceObjects();
          app.DeviceReset();
        }
      } while (SDL_PollEvent(&e));
    }
    const uint64_t t0 = SDL_GetTicksNS();
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    app.Frame();
    ImGui::Render();
    SDL_SetRenderDrawColor(renderer, 17, 18, 21, 255);
    SDL_RenderClear(renderer);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
    if (!test.shot.empty() && ++frame >= test.frames && !app.TestHold()) {
      const bool ok = SaveShot(renderer, test.shot);
      app.Log("shot %s: %s", test.shot.c_str(), ok ? "saved" : SDL_GetError());
      running = false;
    }
    const uint64_t t1 = SDL_GetTicksNS();
    SDL_RenderPresent(renderer);
    stats.Add(app, double(t1 - t0) / 1e6, double(SDL_GetTicksNS() - t0) / 1e6);
    ++drawn;
  }
  stats.Flush(app);
  app.StopSampler();  // S105 A10 (review F4): before SDL / ImGui shut down
  ImGui_ImplSDLRenderer3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
