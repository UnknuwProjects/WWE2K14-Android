// wwe2k14 - the performance overlay (Session 80; Jarrod: "a little fps/frametime/temperature graph ... we'll put the
// toggle in the logging settings"; Winlator-style bar + per-meter toggles + drag/pin, the release after v0.6.0).
//
// --wwe2k14_perf_overlay (default 0, off; the phone launcher: LOGS AND UPDATES -> PERFORMANCE OVERLAY, and the
// in-game panel's GRAPHICS section) draws over the game one Winlator-style bar - the renderer and driver, the CPU
// and RAM, the power, the temperatures, the frame rate, the frame time, and (VERBOSE) the frame-time graph, e.g.
// "VULKAN | TURNIP | CPU 85% | RAM 70% | PWR 2.0 W | CPU 41.9 C | BAT 35.0 C | 60 FPS | 16.6 MS | GPU 8.2 MS".
// 1 = light (Jarrod: "more want just the numbers, and no box either, don't want it to be too noticeable"): the
// numbers alone, small, with a soft shadow; 2 = verbose: a black plate with a red top rule, the numbers and the
// last 2 seconds of frame times as a small graph at the right end of the line, GameHub style (as tall as the
// text line, three line-heights wide), lines at 16.7 ms (60 fps) and 33.3 ms (30 fps). The frame times
// are the game's own (its frames, FrameStats::OnSwap - as the frame log's frame_ms); the presented rate comes from
// rdr::g_presented ("60/120 FPS" when the two differ by more than 3). The battery temperature is the battery's,
// from Android's battery broadcast (GameActivity.java -> nativeBatteryTemperature, tenths of a degree): the one
// every app may read; none on the PC.
//
// Every meter is its own toggle (--wwe2k14_perf_meters, one bit each, default all on; OFF = all off, LIGHT/VERBOSE
// = the saved selection; the graph is not a bit - VERBOSE is the graph). A meter the OS will not give a normal app
// shows "--", never a made-up number: the GPU time is the renderer's own timestamp (rdr::g_gpu_last_us, "--" when
// timestamps are off); the CPU % is /proc/stat, or the clocks against their maximums where newer Android keeps
// /proc/stat from apps (a frequency ratio, not a load share - the two are never mixed up in the code); the RAM %
// is the ActivityManager's number, pushed in from Java, or /proc/meminfo; the power is the BatteryManager's
// current_now x the broadcast voltage, pushed in from Java, or the battery's current_now x voltage_now; the CPU
// temperature is the best readable thermal zone. See work/fps-hud-study.md for where each number comes from and
// what it does on a Mali-G68 MC4 phone.
//
// The bar is draggable while unpinned and pinned by default: pinned it cannot be grabbed or tapped at all (NoMove
// + NoInputs, so touches pass through to the game exactly as when the overlay is off); unpinned, drag it by the bar
// itself, and the position is saved to launcher_settings.json (perf_x / perf_y) so it survives restarts. On
// Android the Java pad lets a touch that starts inside the draggable bar fall through to the game surface
// (TouchOverlay.java polls nativeHudHit, the panel's nativePanelOpen contract); the pad never sees it, so dragging
// the bar never also drives the game.
//
// The overlay is live: Install() always installs the dialog, and OnDraw returns at once when the mode is 0, so
// the panel (or the launcher, at the next start) can switch it on/off/verbose without a restart. When off it costs
// nothing per present beyond the early-out (PushFrame already early-outs the same way).
// An ImGui overlay, as the check banner (src\check_prompt.h): it is not in screenshots or clips (they capture the
// game's own picture).
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cctype>
#include <climits>  // INT_MIN, for the battery temperature's "no value yet" sentinel
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <rex/cvar.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>

#include "gfx_settings.h"     // the meter bits, launcher_settings.json's path and text reads/writes
#include "renderer/overlay.h"  // Session 100: rdr::g_presented; the GPU time (g_gpu_last_us)
#include "android_thermal.h"   // Session 112: the battery temperature's home (the thermal reader owns it)

#include <imgui.h>

#if defined(__ANDROID__)
#include <jni.h>
#include <unistd.h>  // sysconf, for the CPU clocks fallback below
#endif

REXCVAR_DECLARE(int32_t, wwe2k14_perf_overlay);
REXCVAR_DECLARE(int32_t, wwe2k14_perf_meters);
REXCVAR_DECLARE(int32_t, wwe2k14_perf_pinned);
REXCVAR_DECLARE(int32_t, wwe2k14_perf_x);
REXCVAR_DECLARE(int32_t, wwe2k14_perf_y);

namespace wwe2k14::perf_overlay {

inline constexpr uint32_t kHistory = 120;  // frames in the graph (2 s at 60 fps)

struct Data {
  std::array<std::atomic<float>, kHistory> ms{};  // a ring of the game's frame times
  std::atomic<uint32_t> next{0};                   // frames pushed so far
  std::atomic<int> ram_pct{-1};                    // Java: ActivityManager used %, -1 = no value yet
  std::atomic<int> power_mw{-1};                   // Java: BatteryManager watts in mW, -1 = no value yet
};

inline Data& D() {
  static Data d;
  return d;
}

// The game's frame thread (FrameStats::OnSwap), every frame after the first.
inline void PushFrame(double ms) {
  if (REXCVAR_GET(wwe2k14_perf_overlay) <= 0) return;
  Data& d = D();
  const uint32_t i = d.next.load(std::memory_order_relaxed);
  d.ms[i % kHistory].store(float(ms), std::memory_order_relaxed);
  d.next.store(i + 1, std::memory_order_release);
}

// The bar's last rect on screen, in ImGui display pixels (io.DisplaySize space), for the hit tests
// below: true while the bar is drawn and draggable, so a touch that starts on it falls through to the
// game surface instead of the pad. Written on the UI thread (OnDraw), read on Android's UI thread. The
// rect is NOT in the phone's physical pixels: on the user's phone DisplaySize is 889.6x400.3 while the
// screen is 2400x1080, so a physical-pixel touch compared against this rect directly almost never
// matches - the bar would not drag with the panel closed, because the pad eats the touch first. Callers
// with physical pixels go through HudHitPhysical below, which scales them first; the display size is
// stored beside the rect for that.
inline std::atomic<float> g_bar_x{0}, g_bar_y{0}, g_bar_w{0}, g_bar_h{0};
inline std::atomic<float> g_display_w{0}, g_display_h{0};
inline std::atomic<bool> g_bar_draggable{false};

inline bool HudHit(float x, float y) {
  if (!g_bar_draggable.load(std::memory_order_relaxed)) return false;
  return x >= g_bar_x.load(std::memory_order_relaxed) &&
         x < g_bar_x.load(std::memory_order_relaxed) + g_bar_w.load(std::memory_order_relaxed) &&
         y >= g_bar_y.load(std::memory_order_relaxed) &&
         y < g_bar_y.load(std::memory_order_relaxed) + g_bar_h.load(std::memory_order_relaxed);
}

// The same test for a touch in the phone's physical pixels (the Java pad, the menu finger path): scale
// into display pixels first, with the display size OnDraw stored and the physical size the caller passes
// (its own view or window size, so the scale is always the current one). False until the first frame
// stored a display size, so a touch before the bar is drawn never matches.
inline bool HudHitPhysical(float x, float y, float phys_w, float phys_h) {
  const float dw = g_display_w.load(std::memory_order_relaxed);
  const float dh = g_display_h.load(std::memory_order_relaxed);
  if (dw <= 0.0f || dh <= 0.0f || phys_w <= 0.0f || phys_h <= 0.0f) return false;
  return HudHit(x * dw / phys_w, y * dh / phys_h);
}

#if defined(__ANDROID__)
// The phone's own numbers, read from the OS (Winlator's way: /proc and sysfs, the files a normal app may
// read). Refreshed at most once a second, never per frame. Anything unreadable stays "no value" and its
// meter shows "--": a missing number is honest, a made-up one is not.
struct DeviceStats {
  bool have_cpu = false;       // CPU % from /proc/stat, or the clocks fallback below
  double cpu_pct = 0.0;
  bool have_ram = false;       // RAM used % from Java (ActivityManager) or /proc/meminfo
  double ram_pct = 0.0;
  bool have_power = false;     // watts from Java (BatteryManager) or current_now x voltage_now (or power_now)
  double watts = 0.0;
  bool have_cpu_temp = false;  // degrees C from the best readable thermal zone
  double cpu_temp_c = 0.0;
};

// One line in the log, once, so the next logs zip names the failing step
// instead of guessing: what each reader found (or why it found nothing).
// Filled by the readers below; RefreshStats prints it on the first refresh.
struct Diag {
  std::string cpu = "not-run";
  std::string ram = "not-run";
  std::string power = "not-run";
  std::string cputemp = "not-run";
};

inline Diag& DiagState() {
  static Diag d;
  return d;
}

namespace detail {

// One line from a small file; false when the file is not there or not readable.
inline bool ReadLine(const char* path, char* buf, size_t n) {
  std::FILE* f = std::fopen(path, "r");
  if (!f) return false;
  const bool ok = std::fgets(buf, int(n), f) != nullptr;
  std::fclose(f);
  return ok;
}

inline bool Readable(const char* path) {
  char buf[16];
  return ReadLine(path, buf, sizeof(buf));
}

// The CPU % from the clocks: the average current clock against the top clock, over the cores that answer
// (Winlator's CPUStatus fallback; THPS4's readCpuLoad). Only used when /proc/stat gives nothing: a
// frequency ratio is not a load share, and the two are never mixed - /proc/stat wins whenever it reads.
inline void ReadCpuClocks(DeviceStats& s) {
  unsigned long long cur = 0, max = 0;
  const long cores = sysconf(_SC_NPROCESSORS_ONLN);
  if (cores <= 0 || cores > 64) return;
  char path[128], buf[32];
  for (long cpu = 0; cpu < cores; ++cpu) {
    std::snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%ld/cpufreq/scaling_cur_freq", cpu);
    if (!ReadLine(path, buf, sizeof(buf))) continue;
    const unsigned long long c = std::strtoull(buf, nullptr, 10);
    std::snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%ld/cpufreq/cpuinfo_max_freq", cpu);
    if (!ReadLine(path, buf, sizeof(buf))) continue;
    const unsigned long long m = std::strtoull(buf, nullptr, 10);
    if (c > 0 && m > 0) {
      cur += c;
      max += m;
    }
  }
  if (max == 0) return;
  s.cpu_pct = 100.0 * double(cur) / double(max);
  s.have_cpu = true;
  DiagState().cpu = "clocks";
}

// The CPU %: /proc/stat's "cpu" line, the delta of (total - idle) / total between two samples (Winlator's
// CPUStatus). No number until the second sample: the first refresh only stores the baseline. Where newer
// Android keeps /proc/stat from apps (SELinux: the untrusted_app domain has no read on it, so fopen fails
// here and in perf_sys.h's ReadRaw alike), the clocks above answer instead.
inline void ReadCpu(DeviceStats& s) {
  static unsigned long long prev_total = 0, prev_idle = 0;  // %llu matches unsigned long long
  static bool have_prev = false;                            // (uint64_t is unsigned long on LP64)
  char buf[256];
  if (ReadLine("/proc/stat", buf, sizeof(buf))) {
    unsigned long long user = 0, nice = 0, system = 0, idle = 0, iowait = 0, irq = 0, softirq = 0, steal = 0;
    if (std::sscanf(buf, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &user, &nice, &system, &idle, &iowait,
                    &irq, &softirq, &steal) >= 4) {
      const unsigned long long total = user + nice + system + idle + iowait + irq + softirq + steal;
      const unsigned long long idle_all = idle + iowait;
      if (have_prev && total > prev_total) {
        const unsigned long long d_total = total - prev_total, d_idle = idle_all - prev_idle;
        if (d_idle <= d_total) {  // a counter that went backwards is a bad sample, not a negative load
          s.cpu_pct = 100.0 * double(d_total - d_idle) / double(d_total);
          s.have_cpu = true;
          DiagState().cpu = "stat";
          prev_total = total;
          prev_idle = idle_all;
          return;
        }
      }
      if (!have_prev) DiagState().cpu = "stat-baseline";
      prev_total = total;
      prev_idle = idle_all;
      have_prev = true;
    } else {
      DiagState().cpu = "stat-unparsable";
    }
  } else {
    DiagState().cpu = std::string("stat-denied: ") + std::strerror(errno);
  }
  // /proc/stat gave nothing (denied, unparsable, or the first sample): the clocks.
  ReadCpuClocks(s);
}

// The RAM %: the ActivityManager's number, pushed in from Java (GameActivity: the official API, which answers
// on every phone), or /proc/meminfo's MemTotal and MemAvailable (used = total - available, as Winlator does).
inline void ReadRam(DeviceStats& s) {
  const int pushed = D().ram_pct.load(std::memory_order_relaxed);
  if (pushed >= 0 && pushed <= 100) {
    s.ram_pct = double(pushed);
    s.have_ram = true;
    DiagState().ram = "java";
    return;
  }
  std::FILE* f = std::fopen("/proc/meminfo", "r");
  if (!f) {
    DiagState().ram = std::string("meminfo-denied: ") + std::strerror(errno);
    return;
  }
  unsigned long long total = 0, avail = 0;  // %llu matches unsigned long long (see ReadCpu)
  char buf[256];
  while (std::fgets(buf, int(sizeof(buf)), f)) {
    if (std::sscanf(buf, "MemTotal: %llu kB", &total) == 1) continue;
    if (std::sscanf(buf, "MemAvailable: %llu kB", &avail) == 1) continue;
  }
  std::fclose(f);
  if (total == 0 || avail == 0 || avail > total) {  // no MemAvailable line: no value, not 100%
    DiagState().ram = "meminfo-no-lines";
    return;
  }
  s.ram_pct = 100.0 * double(total - avail) / double(total);
  s.have_ram = true;
  DiagState().ram = "meminfo";
}

// The power (W): the BatteryManager's current_now x the broadcast voltage, pushed in from Java
// (GameActivity: the official API, which answers even where sysfs does not), or the battery's
// current_now x voltage_now from sysfs, battery, bms or main (Winlator's order); power_now, when the
// phone exposes it, is read straight. The paths are probed once and kept: a phone either exposes them
// or it does not. A current under 1 mA reads as no value: a phone at idle still draws hundreds of mA,
// so a live node never sits at zero.
inline void ReadPower(DeviceStats& s) {
  const int mw = D().power_mw.load(std::memory_order_relaxed);
  if (mw >= 0) {
    s.watts = double(mw) / 1000.0;
    s.have_power = true;
    DiagState().power = "java";
    return;
  }
  static std::string current_path, voltage_path, power_path;
  static bool probed = false;
  if (!probed) {
    probed = true;
    static const char* kDirs[] = {"battery", "bms", "main"};
    char path[128];
    for (const char* dir : kDirs) {
      std::snprintf(path, sizeof(path), "/sys/class/power_supply/%s/power_now", dir);
      if (power_path.empty() && Readable(path)) power_path = path;
      std::snprintf(path, sizeof(path), "/sys/class/power_supply/%s/current_now", dir);
      if (current_path.empty() && Readable(path)) current_path = path;
      std::snprintf(path, sizeof(path), "/sys/class/power_supply/%s/voltage_now", dir);
      if (voltage_path.empty() && Readable(path)) voltage_path = path;
    }
  }
  char buf[32];
  if (!power_path.empty() && ReadLine(power_path.c_str(), buf, sizeof(buf))) {
    const double uw = std::atof(buf);
    if (uw > 0.0) {
      s.watts = uw / 1e6;
      s.have_power = true;
      DiagState().power = "sysfs-power_now";
      return;
    }
    // A zero power_now is a dead node, not zero watts: fall through to current x voltage.
  }
  if (current_path.empty() || voltage_path.empty()) {
    DiagState().power = "sysfs-none";
    return;
  }
  if (!ReadLine(current_path.c_str(), buf, sizeof(buf))) return;
  const double ua = std::fabs(std::atof(buf));
  if (!ReadLine(voltage_path.c_str(), buf, sizeof(buf))) return;
  const double uv = std::atof(buf);
  if (ua < 1000.0 || uv <= 0.0) return;  // not live: no value, not zero watts
  s.watts = ua * uv / 1e12;
  s.have_power = true;
  DiagState().power = "sysfs";
}

// The CPU temperature: the best readable thermal zone, ranked by type (Winlator's CPUStatus order:
// cpu-silicon first, then cpu-0, the cpu clusters, the SoC sensors; gpu zones are skipped outright).
// Every readable CPU-like zone is kept, best first, and each is tried in turn: a zone that stops
// answering falls through to the next instead of leaving the meter blank (THPS4's findCpuZones).
// Both roots are searched (/sys/class/thermal and /sys/devices/virtual/thermal). The value is
// millidegrees, sane only between 1 and 150 C.
inline void ReadCpuTemp(DeviceStats& s) {
  static std::vector<std::string> temp_paths;  // readable CPU-like zones, best first
  static bool probed = false;
  if (!probed) {
    probed = true;
    static const char* kRoots[] = {"/sys/class/thermal", "/sys/devices/virtual/thermal"};
    std::vector<std::pair<int, std::string>> found;
    for (const char* root : kRoots) {
      for (int i = 0; i < 64; ++i) {
        char type_path[128], temp[128], type[64];
        std::snprintf(type_path, sizeof(type_path), "%s/thermal_zone%d/type", root, i);
        if (!ReadLine(type_path, type, sizeof(type))) continue;
        if (std::strstr(type, "gpu")) continue;
        int rank = 100;
        if (std::strstr(type, "cpu-silicon")) rank = 0;
        else if (std::strstr(type, "cpu-0")) rank = 1;
        else if (std::strstr(type, "cpuss") || std::strstr(type, "mtktscpu") || std::strstr(type, "cpu")) rank = 2;
        else if (std::strstr(type, "s5p-tmu")) rank = 3;
        else if (std::strstr(type, "soc")) rank = 4;
        else if (std::strstr(type, "cputop") || std::strstr(type, "tsens")) rank = 5;
        else if (std::strstr(type, "cluster") || std::strstr(type, "big") || std::strstr(type, "little")) rank = 6;
        else continue;
        std::snprintf(temp, sizeof(temp), "%s/thermal_zone%d/temp", root, i);
        if (!Readable(temp)) continue;
        found.push_back({rank, temp});
      }
    }
    std::sort(found.begin(), found.end(),
              [](const std::pair<int, std::string>& a, const std::pair<int, std::string>& b) {
                return a.first < b.first;
              });
    for (const auto& f : found) {
      if (std::find(temp_paths.begin(), temp_paths.end(), f.second) == temp_paths.end())
        temp_paths.push_back(f.second);
    }
    if (temp_paths.empty()) DiagState().cputemp = "no-readable-zone";
  }
  char buf[32];
  for (const std::string& path : temp_paths) {
    if (!ReadLine(path.c_str(), buf, sizeof(buf))) continue;
    const double c = std::atof(buf) / 1000.0;
    if (c < 1.0 || c > 150.0) continue;
    s.cpu_temp_c = c;
    s.have_cpu_temp = true;
    DiagState().cputemp = path;
    return;
  }
}

// One refresh at most once a second; the first call only stores the CPU baseline.
inline void RefreshStats(DeviceStats& s) {
  static auto last = std::chrono::steady_clock::now() - std::chrono::seconds(2);
  const auto now = std::chrono::steady_clock::now();
  if (now - last < std::chrono::seconds(1)) return;
  last = now;
  ReadCpu(s);
  ReadRam(s);
  ReadPower(s);
  ReadCpuTemp(s);
  // Once: what each reader found, so the next logs zip names the failing step
  // instead of guessing (v0.6.5 showed "--" for all four with no line saying why).
  static bool said = false;
  if (!said) {
    said = true;
    const Diag& d = DiagState();
    REXLOG_INFO("[wwe2k14][perf] meters: cpu={} ram={} power={} cputemp={}", d.cpu, d.ram, d.power, d.cputemp);
  }
}

}  // namespace detail
#endif  // defined(__ANDROID__)

// The driver this run is using, short: TURNIP / PANVK for the bundled drivers (the panel's kPanelDrivers
// names, kept in step), the file name cleaned up for anything else (an imported driver included), STOCK
// for the phone's own driver.
inline std::string DriverShortName() {
  const std::string file = rex::cvar::GetFlagByName("wwe2k14_android_driver");
  if (file.empty()) return "STOCK";
  if (file == "libvulkan_freedreno.so") return "TURNIP";
  if (file == "libvulkan_panfrost.so") return "PANVK";
  std::string name = file;
  static const char* kPrefix = "libvulkan_";
  if (name.rfind(kPrefix, 0) == 0) name.erase(0, std::strlen(kPrefix));
  if (name.size() > 3 && name.compare(name.size() - 3, 3, ".so") == 0) name.erase(name.size() - 3);
  for (char& c : name) c = char(std::toupper(static_cast<unsigned char>(c)));
  return name.empty() ? file : name;
}

class Overlay final : public rex::ui::ImGuiDialog {
 public:
  explicit Overlay(rex::ui::ImGuiDrawer* drawer) : rex::ui::ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    // Live toggle: off returns at once and costs nothing (PushFrame early-outs the same way).
    const int mode = REXCVAR_GET(wwe2k14_perf_overlay);
    if (mode <= 0) {
      g_bar_draggable.store(false, std::memory_order_relaxed);
      return;
    }
    const int meters = std::clamp(REXCVAR_GET(wwe2k14_perf_meters), 0, gfxs::kPerfMetersAll);
    if (meters == 0) {  // every meter off: nothing to draw, and nothing to drag
      g_bar_draggable.store(false, std::memory_order_relaxed);
      return;
    }
    Data& d = D();
    const uint32_t count = d.next.load(std::memory_order_acquire);
    const uint32_t n = std::min(count, kHistory);
    // The graph's frames, oldest first; the frame rate over the last second, the frame time over the last 10 frames.
    std::array<float, kHistory> graph{};
    for (uint32_t k = 0; k < n; ++k) graph[k] = d.ms[(count - n + k) % kHistory].load(std::memory_order_relaxed);
    double second = 0.0, recent = 0.0;
    uint32_t in_second = 0, in_recent = 0;
    for (uint32_t k = n; k-- > 0;) {
      if (second < 1000.0) second += graph[k], ++in_second;
      if (in_recent < 10) recent += graph[k], ++in_recent;
    }
    const double fps = second > 0.0 ? 1000.0 * in_second / second : 0.0;
    const double frame_ms = in_recent ? recent / in_recent : 0.0;
    // Session 100 (Jarrod's phone test of the decoupled 120): with the new renderer the pictures that reach the screen each second too
    // (the in-betweens included); the FPS and the graph stay the game's own frames.
    static uint64_t last_presented = 0;
    static auto last_at = std::chrono::steady_clock::now();
    static double shown = 0.0;
    const uint64_t presented = rdr::g_presented.load(std::memory_order_relaxed);
    const auto now = std::chrono::steady_clock::now();
    const double span = std::chrono::duration<double>(now - last_at).count();
    if (span >= 0.5) {
      shown = double(presented - last_presented) / span;
      last_presented = presented;
      last_at = now;
    }
    // Compact (Jarrod: "(N shown)" felt lengthy): "60 FPS" when the two agree, game / shown ("60/120 FPS") when they do not.
    char rate[32];
    if (presented && std::abs(shown - fps) > 3.0)
      std::snprintf(rate, sizeof(rate), "%.0f/%.0f FPS", fps, shown);
    else
      std::snprintf(rate, sizeof(rate), "%.0f FPS", fps);
    // Green as a game overlay; the frame time yellow over 20 ms, red over 33 ms. The frame rate and the
    // frame time wear this colour; the other meters stay white (a temperature or a wattage is not good or
    // bad on its own).
    const ImVec4 rate_color = frame_ms > 33.4 ? ImVec4(1.0f, 0.4f, 0.35f, 1.0f)
                              : frame_ms > 20.0 ? ImVec4(1.0f, 0.85f, 0.3f, 1.0f)
                                                : ImVec4(0.35f, 1.0f, 0.35f, 1.0f);

    // The bar's segments: a label (dimmed) and a value (white, or the frame-time colour for the rate).
    // A meter with no value shows "--", never a made-up number.
    struct Segment {
      const char* label;  // with the trailing space, or "" for a bare value (the rate)
      std::string value;
      ImVec4 color;
    };
    std::vector<Segment> segments;
    const ImVec4 white(1.0f, 1.0f, 1.0f, 1.0f);
    if (meters & gfxs::kPerfMeterGpuDriver) {
      segments.push_back({"", "VULKAN", white});
      segments.push_back({"", DriverShortName(), white});
    }
#if defined(__ANDROID__)
    DeviceStats stats;
    detail::RefreshStats(stats);
    if (meters & gfxs::kPerfMeterCpu) {
      char v[16];
      if (stats.have_cpu) std::snprintf(v, sizeof(v), "%.0f%%", stats.cpu_pct);
      else std::snprintf(v, sizeof(v), "--%%");
      segments.push_back({"CPU ", v, white});
    }
    if (meters & gfxs::kPerfMeterRam) {
      char v[16];
      if (stats.have_ram) std::snprintf(v, sizeof(v), "%.0f%%", stats.ram_pct);
      else std::snprintf(v, sizeof(v), "--%%");
      segments.push_back({"RAM ", v, white});
    }
    if (meters & gfxs::kPerfMeterPower) {
      char v[16];
      if (stats.have_power) std::snprintf(v, sizeof(v), "%.1f W", stats.watts);
      else std::snprintf(v, sizeof(v), "-- W");
      segments.push_back({"PWR ", v, white});
    }
    if (meters & gfxs::kPerfMeterCpuTemp) {
      char v[16];
      if (stats.have_cpu_temp) std::snprintf(v, sizeof(v), "%.1f C", stats.cpu_temp_c);
      else std::snprintf(v, sizeof(v), "--.- C");
      segments.push_back({"CPU ", v, white});
    }
    if (meters & gfxs::kPerfMeterBatteryTemp) {
      const int tenths = wwe2k14::android_thermal::BatteryTenths();  // Session 112: the thermal reader owns it now
      char v[16];
      if (tenths != INT_MIN) std::snprintf(v, sizeof(v), "%.1f C", tenths / 10.0);
      else std::snprintf(v, sizeof(v), "--.- C");
      segments.push_back({"BAT ", v, white});
    }
#endif  // defined(__ANDROID__)
    if (meters & gfxs::kPerfMeterFps) segments.push_back({"", rate, rate_color});
    if (meters & gfxs::kPerfMeterFrameMs) {
      char v[16];
      std::snprintf(v, sizeof(v), "%.1f MS", frame_ms);
      segments.push_back({"", v, rate_color});
    }
    if (meters & gfxs::kPerfMeterGpuMs) {
      // The GPU's own frame cost, from the renderer's timestamps (lane 269); 0 = no timestamps, so no value.
      const uint32_t gpu_us = rdr::g_gpu_last_us.load(std::memory_order_relaxed);
      char v[16];
      if (gpu_us != 0) std::snprintf(v, sizeof(v), "%.1f MS", gpu_us / 1000.0);
      else std::snprintf(v, sizeof(v), "-- MS");
      segments.push_back({"GPU ", v, white});
    }
    if (segments.empty()) {  // only Android-only meters, on a build without them: nothing to draw
      g_bar_draggable.store(false, std::memory_order_relaxed);
      return;
    }

    // Sized to the screen: the phone's 1440-row screen gets text as large as a 720p window's at its size.
    const float scale = std::max(1.0f, io.DisplaySize.y / 720.0f);
    // One line per run, for the bar drag's coordinate check: the bar's rect is in these pixels, while the
    // Java touch is in the panel's physical pixels - the two disagree by ~2.7x on the user's phone, so
    // the Java hit test scales the touch first (HudHitPhysical, nativeHudHit) instead of comparing raw
    // pixels. (The SDL filter below compares SDL mouse coords, which are already in these pixels.)
    static bool said_size = false;
    if (!said_size) {
      said_size = true;
      REXLOG_INFO("[wwe2k14][perf] DisplaySize {}x{}, framebuffer scale {}x{}", io.DisplaySize.x,
                  io.DisplaySize.y, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    }
    const bool verbose = mode >= 2;
    const bool pinned = REXCVAR_GET(wwe2k14_perf_pinned) != 0;
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                   ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove |
                                   (pinned ? ImGuiWindowFlags_NoInputs : ImGuiWindowFlags_None);

    // The drag (unpinned only; pinned the bar cannot move, and NoInputs keeps every touch for the game).
    // The position is the bar's top-left in display pixels; a drag ends with a save to the launcher's
    // settings, so it survives restarts. The mouse is the synthetic mouse on Android (the Java pad lets a
    // touch that starts on the bar fall through, so the game never sees the drag either).
    if (!placed_) {
      const int sx = REXCVAR_GET(wwe2k14_perf_x), sy = REXCVAR_GET(wwe2k14_perf_y);
      pos_ = (sx >= 0 && sy >= 0) ? ImVec2(float(sx), float(sy)) : ImVec2(8.0f * scale, 8.0f * scale);
      placed_ = true;
    }
    if (pinned) dragging_ = false;  // pinned mid-drag (the panel): the drag is over
    if (!pinned && dragging_) {
      if (ImGui::IsMouseDown(0)) {
        const ImVec2 m = io.MousePos;
        pos_.x = std::clamp(m.x - grab_.x, 0.0f, std::max(0.0f, io.DisplaySize.x - 40.0f));
        pos_.y = std::clamp(m.y - grab_.y, 0.0f, std::max(0.0f, io.DisplaySize.y - 40.0f));
      } else {
        dragging_ = false;
        SavePosition();
      }
    }

    ImGui::SetNextWindowPos(pos_, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(verbose ? 0.85f : 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    if (verbose) ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(13, 13, 13, 255));  // the game's near-black
    if (ImGui::Begin("##wwe2k14_perf", nullptr, flags)) {
      ImGui::SetWindowFontScale((verbose ? 1.1f : 0.9f) * scale);
      const ImVec2 at = ImGui::GetCursorScreenPos();
      ImDrawList* dl = ImGui::GetWindowDrawList();
      const float line_h = ImGui::GetFontSize();
      // The line, segment by segment: the label dimmed, the value in its colour, " | " between them.
      // One pass draws a single layer: LIGHT draws the shadow layer first (black, one pixel down-right,
      // the soft shadow that reads over a bright picture) and then the numbers over it; VERBOSE has the
      // plate behind it instead, so it draws the numbers only.
      const ImVec4 dim(1.0f, 1.0f, 1.0f, 0.65f), sep(1.0f, 1.0f, 1.0f, 0.4f);
      const float off = std::max(1.0f, scale);
      const auto draw_line = [&](const ImVec2& origin, bool shadow) {
        float cx = origin.x;
        const float oy = origin.y + (shadow ? off : 0.0f);
        bool first = true;
        for (const Segment& seg : segments) {
          if (!first) {
            dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(cx + (shadow ? off : 0.0f), oy),
                        shadow ? IM_COL32(0, 0, 0, 150) : ImGui::ColorConvertFloat4ToU32(sep), " | ");
            cx += ImGui::CalcTextSize(" | ").x;
          }
          first = false;
          if (seg.label[0] != '\0') {
            dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(cx + (shadow ? off : 0.0f), oy),
                        shadow ? IM_COL32(0, 0, 0, 150) : ImGui::ColorConvertFloat4ToU32(dim), seg.label);
            cx += ImGui::CalcTextSize(seg.label).x;
          }
          dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(cx + (shadow ? off : 0.0f), oy),
                      shadow ? IM_COL32(0, 0, 0, 150) : ImGui::ColorConvertFloat4ToU32(seg.color),
                      seg.value.c_str());
          cx += ImGui::CalcTextSize(seg.value.c_str()).x;
        }
        return cx - origin.x;
      };
      float line_w = 0.0f;
      if (!verbose) line_w = draw_line(at, true);  // the shadow, under the light numbers
      line_w = draw_line(at, false);               // the numbers themselves
      // The bar's rect, for the Java hit test; the drag starts on a press inside it.
      const ImVec2 win_pos = ImGui::GetWindowPos();
      const ImVec2 win_size = ImGui::GetWindowSize();
      g_bar_x.store(win_pos.x, std::memory_order_relaxed);
      g_bar_y.store(win_pos.y, std::memory_order_relaxed);
      g_bar_w.store(win_size.x, std::memory_order_relaxed);
      g_bar_h.store(win_size.y, std::memory_order_relaxed);
      g_display_w.store(io.DisplaySize.x, std::memory_order_relaxed);
      g_display_h.store(io.DisplaySize.y, std::memory_order_relaxed);
      g_bar_draggable.store(!pinned, std::memory_order_relaxed);
      if (!pinned && !dragging_ && ImGui::IsMouseDown(0)) {
        const ImVec2 m = io.MousePos;
        if (m.x >= win_pos.x && m.x < win_pos.x + win_size.x && m.y >= win_pos.y &&
            m.y < win_pos.y + win_size.y) {
          dragging_ = true;
          grab_ = ImVec2(m.x - win_pos.x, m.y - win_pos.y);
        }
      }
      if (verbose) {
        // The red top rule of the plate (the panel header's rule, 2 px); the graph sits at the
        // right end of the line, GameHub style: as tall as the text line, just wide enough to
        // read (three line-heights). It is the same frame-time graph as before, only smaller.
        // One row only: the Dummy reserves the line plus the graph, so the plate stays one
        // bar tall (the old code had a second Dummy below the line for the big graph).
        dl->AddLine(ImVec2(win_pos.x, win_pos.y + 1.0f * scale),
                    ImVec2(win_pos.x + win_size.x, win_pos.y + 1.0f * scale), IM_COL32(235, 10, 5, 255),
                    2.0f * scale);
        // The graph: 0..50 ms, newest on the right; lines at 60 and 30 fps.
        const float gap = 8.0f * scale;
        const ImVec2 size(3.0f * line_h, line_h);
        const ImVec2 origin = ImVec2(at.x + line_w + gap, at.y);
        const float max_ms = 50.0f;
        const auto y_of = [&](float ms) { return origin.y + size.y * (1.0f - std::min(ms, max_ms) / max_ms); };
        dl->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), IM_COL32(0, 0, 0, 90));
        dl->AddLine(ImVec2(origin.x, y_of(16.7f)), ImVec2(origin.x + size.x, y_of(16.7f)), IM_COL32(90, 255, 90, 70));
        dl->AddLine(ImVec2(origin.x, y_of(33.3f)), ImVec2(origin.x + size.x, y_of(33.3f)), IM_COL32(255, 100, 90, 70));
        if (n >= 2) {
          const float step = size.x / float(kHistory - 1);
          const float x0 = origin.x + size.x - step * float(n - 1);
          for (uint32_t k = 1; k < n; ++k) {
            const ImU32 c = graph[k] > 33.4f   ? IM_COL32(255, 100, 90, 255)
                            : graph[k] > 20.0f ? IM_COL32(255, 215, 80, 255)
                                               : IM_COL32(90, 255, 90, 255);
            dl->AddLine(ImVec2(x0 + step * float(k - 1), y_of(graph[k - 1])), ImVec2(x0 + step * float(k), y_of(graph[k])),
                        c, 1.5f);
          }
        }
        ImGui::Dummy(ImVec2(line_w + gap + size.x, line_h));
      } else {
        ImGui::Dummy(ImVec2(line_w, line_h));
      }
    }
    ImGui::End();
    if (verbose) ImGui::PopStyleColor();
    ImGui::PopStyleVar();
  }

 private:
  // The drag, UI thread only: where the bar sits, whether a drag is running, and where the finger
  // grabbed it. The position is seeded once from the launch flags (or the top-left default).
  bool placed_ = false;
  bool dragging_ = false;
  ImVec2 pos_ = ImVec2(0, 0);
  ImVec2 grab_ = ImVec2(0, 0);

  // A drag ended: the position goes to the launcher's settings, so the next start puts the bar back.
  void SavePosition() {
    const std::filesystem::path path =
        gfxs::LauncherSettingsPath(rex::cvar::GetFlagByName("wwe2k14_settings_file"));
    std::string json = gfxs::ReadFile(path);
    json = gfxs::SetInt(std::move(json), "perf_x", int(pos_.x));
    json = gfxs::SetInt(std::move(json), "perf_y", int(pos_.y));
    gfxs::WriteJson(path, json);
  }
};

// The app's UI setup (OnPostSetup, beside check::Install): always installed; when the mode is 0 OnDraw
// returns at once, so the overlay can be switched on and off live from the panel.
inline void Install(rex::ui::ImGuiDrawer* drawer, std::function<void(std::function<void()>)> post_ui) {
  if (!drawer || !post_ui) return;
  post_ui([drawer] {
    static Overlay* overlay = nullptr;  // for the whole run (the drawer outlives the game)
    if (!overlay) overlay = new Overlay(drawer);
  });
}

}  // namespace wwe2k14::perf_overlay

#if defined(__ANDROID__)
// GameActivity.java: Android's battery broadcast (EXTRA_TEMPERATURE, tenths of a degree C), at start and on changes.
extern "C" JNIEXPORT void JNICALL Java_com_unknuw_wwe2k14_unofficial_GameActivity_nativeBatteryTemperature(JNIEnv*, jclass,
                                                                                                         jint tenths) {
  wwe2k14::android_thermal::g_battery_tenths.store(int(tenths), std::memory_order_relaxed);  // Session 112: the thermal reader owns it now
}
// GameActivity.java: the ActivityManager's used % (0-100) and the BatteryManager's watts in mW, pushed every
// 2 s while the game runs. Java sends nothing when it has no value, so -1 here stays "no value yet".
extern "C" JNIEXPORT void JNICALL Java_com_unknuw_wwe2k14_unofficial_GameActivity_nativeDeviceRam(JNIEnv*, jclass,
                                                                                                 jint pct) {
  if (pct >= 0 && pct <= 100)
    wwe2k14::perf_overlay::D().ram_pct.store(int(pct), std::memory_order_relaxed);
}
extern "C" JNIEXPORT void JNICALL Java_com_unknuw_wwe2k14_unofficial_GameActivity_nativeDevicePower(JNIEnv*, jclass,
                                                                                                  jint mw) {
  if (mw >= 0) wwe2k14::perf_overlay::D().power_mw.store(int(mw), std::memory_order_relaxed);
}
// TouchOverlay.java: true when this touch starts on the bar while it is draggable (unpinned), so the pad
// lets it fall through to the game surface and the bar can be dragged; false otherwise (pinned, off, or
// outside the bar), so the pad handles it as usual. x, y are the view's physical pixels and view_w,
// view_h its size; the test scales them to display pixels (HudHitPhysical), since the bar's rect is in
// io.DisplaySize space and the two disagree by ~2.7x.
extern "C" JNIEXPORT jboolean JNICALL Java_com_unknuw_wwe2k14_unofficial_TouchOverlay_nativeHudHit(JNIEnv*, jclass,
                                                                                                    jfloat x, jfloat y,
                                                                                                    jfloat view_w,
                                                                                                    jfloat view_h) {
  return wwe2k14::perf_overlay::HudHitPhysical(x, y, view_w, view_h) ? JNI_TRUE : JNI_FALSE;
}
#endif
