// Copyright (c) 2026 UnknuwProjects
// SPDX-License-Identifier: GPL-3.0-or-later
// wwe2k14 Android port (v0.6.0): offered GPU driver packs, the way ARMSX2 does it. The launcher fetches the driver
// projects' GitHub releases, filtered to the phone's own GPU family, and installs the pack the player picks through
// the existing DriverImport path (a .zip with meta.json + the .so, into getFilesDir()/drivers/). Nothing here downloads
// or loads a driver itself: the feed only names the packs, the Java side fetches them, DriverImport stores them.
// Pure (nlohmann::json + strings), so it can be checked on a PC.
//
// The families and their packs come from ARMSX2's driver list (armsx2.org/driver, December 2026) and a survey of
// the other public driver packs (December 2026; see work/driver-packs-report.md): Turnip for Adreno, MaliSX2 and
// PanVK for Mali, MdiEx and RADV Xclipse for Xclipse; PowerVR and the older Mali-T series stay on the system
// driver. One driver per family per channel — the same driver from a second builder is an alternative, noted in
// the report, not offered here. The list is read from each project's GitHub releases, so it follows whatever gets
// published next — no pack is bundled here and no version is frozen in.
#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace wwe2k14::driver_feed {

// The GPU families ARMSX2's driver list knows, from the GPU's own name (VkPhysicalDeviceProperties.deviceName).
enum class GpuFamily { kUnknown, kAdreno, kMali, kXclipse, kPowerVR };

inline const char* FamilyName(GpuFamily f) {
  switch (f) {
    case GpuFamily::kAdreno: return "Adreno";
    case GpuFamily::kMali: return "Mali";
    case GpuFamily::kXclipse: return "Xclipse";
    case GpuFamily::kPowerVR: return "PowerVR";
    default: return "unknown";
  }
}

inline GpuFamily DetectFamily(const std::string& device) {
  if (device.find("Adreno") != std::string::npos) return GpuFamily::kAdreno;
  if (device.find("Mali") != std::string::npos) return GpuFamily::kMali;
  // RADV on Xclipse reports itself as AMD Radeon Graphics (RADV ...), not Xclipse.
  if (device.find("Xclipse") != std::string::npos || device.find("RADV") != std::string::npos) return GpuFamily::kXclipse;
  if (device.find("PowerVR") != std::string::npos) return GpuFamily::kPowerVR;
  return GpuFamily::kUnknown;
}

// The Adreno model number from the name ("Adreno (TM) 830" -> 830). "Adreno (TM) A12" is the 613 (ARMSX2 reads
// that name as the 613). 0 = the name carries no model.
inline int AdrenoModel(const std::string& device) {
  const size_t at = device.find("Adreno");
  if (at == std::string::npos) return 0;
  size_t i = at + 6;
  while (i < device.size() && !(device[i] >= '0' && device[i] <= '9') && device[i] != 'A') ++i;
  if (i >= device.size()) return 0;
  if (device[i] == 'A') {  // "A12"
    int n = 0;
    for (size_t j = i + 1; j < device.size() && device[j] >= '0' && device[j] <= '9'; ++j) n = n * 10 + (device[j] - '0');
    return n == 12 ? 613 : 0;
  }
  int n = 0;
  for (; i < device.size() && device[i] >= '0' && device[i] <= '9'; ++i) n = n * 10 + (device[i] - '0');
  return n;
}

// The Mali G number from the name ("Mali-G68 MC4" -> 68; "Immortalis-G715" -> 715). 0 = the name carries no model.
inline int MaliModel(const std::string& device) {
  if (device.find("G1-Ultra") != std::string::npos) return 1001;  // Mali-G1-Ultra has no number to parse
  const size_t at = device.find("-G");
  if (at == std::string::npos) return 0;
  int n = 0;
  for (size_t i = at + 2; i < device.size() && device[i] >= '0' && device[i] <= '9'; ++i) n = n * 10 + (device[i] - '0');
  return n;
}

// The Xclipse model number from the name ("Xclipse 920" -> 920). 0 = the name carries no model.
inline int XclipseModel(const std::string& device) {
  const size_t at = device.find("Xclipse");
  if (at == std::string::npos) return 0;
  size_t i = at + 7;
  while (i < device.size() && !(device[i] >= '0' && device[i] <= '9')) ++i;
  int n = 0;
  for (; i < device.size() && device[i] >= '0' && device[i] <= '9'; ++i) n = n * 10 + (device[i] - '0');
  return n;
}

// MaliSX2's supported list (bmdhacks/malisx2), as ARMSX2 offers it: G31, G51, G52, G76, G57, G68, G77, G78,
// G310, G510, G610, G710, G615, G715. G71/G72 are PanVK's, not MaliSX2's; G620/G720 are named in the 0.6.x
// notes but ARMSX2 does not offer them yet (see MaliDriverSupports).
inline bool MaliSupported(int model) {
  switch (model) {
    case 31: case 51: case 52: case 76: case 57: case 68: case 77: case 78:
    case 310: case 510: case 610: case 710: case 615: case 715:
      return true;
    default:
      return false;
  }
}

// The GPUs MaliSX2's own releases say the driver covers (0.6.1): the offered list plus G620 and G720, which
// ARMSX2 has not offered yet — the driver lists them, ARMSX2 has not tried them there.
inline bool MaliDriverSupports(int model) {
  return MaliSupported(model) || model == 620 || model == 720;
}

// PanVK (JimVulkan/mali-panvk, Mesa 27): the full Mesa driver — Bifrost G31/G51/G52/G71/G72/G76, Valhall
// G57/G68/G77/G78, and the CSF GPUs G610/G710/G615/G715/G720, Immortalis-G925 and Mali-G1-Ultra (1001).
inline bool PanvkSupported(int model) {
  switch (model) {
    case 31: case 51: case 52: case 71: case 72: case 76: case 57: case 68: case 77: case 78:
    case 610: case 710: case 615: case 715: case 720: case 925: case 1001:
      return true;
    default:
      return false;
  }
}

// One place a pack comes from: a GitHub repo whose releases carry the packs.
struct FeedSource {
  const char* repo;          // "bmdhacks/armsx2-turnip"
  const char* asset_prefix;  // the file name must start with this ("" = any)
  const char* asset_contains;  // the file name must contain this ("" = any; the Qualcomm branch, 891 for 8xx, 886 for 7xx)
  const char* asset_suffix;  // the file name must end with this ("" = any)
  const char* name;          // shown: "ARMSX2 Turnip"
  const char* note;          // which phones / why this one
  const char* note_id;       // v0.6.2: the note in Indonesian (the launcher follows the language)
  bool recommended;          // the first pick for its family
  bool all_assets;           // every matching asset is an offer (MdiEx: one pack per chip); else the newest match only
  const char* asset_excludes;  // comma-separated substrings the file name must not hold ("" = none; RADV's Wayland/glibc builds)
};

// The sources for this phone's GPU, recommended first. Empty = the system driver is the only answer.
inline std::vector<FeedSource> SourcesFor(GpuFamily family, int adreno_model, int mali_model) {
  switch (family) {
    case GpuFamily::kAdreno: {
      // One Turnip per tier: the same driver from a second builder is one channel, and the launcher offers the
      // best-kept one (the others are in the report). The Qualcomm package is a second channel — the vendor's
      // own driver, pulled out of a newer phone — and its branch is tied to the tier (891 for 8xx, 886 for 7xx).
      if (adreno_model >= 800) {
        return {{"StevenMXZ/Adreno-Tools-Drivers", "Turnip_", "", ".zip", "StevenMXZ Turnip",
                 "Adreno 8xx: the gen8 Turnip builds, one file for 6xx/7xx/8xx.",
                 "Adreno 8xx: build Turnip gen8, satu file untuk 6xx/7xx/8xx.", true, false, ""},
                {"StevenMXZ/Adreno-Tools-Drivers", "v", "891", ".zip", "Qualcomm",
                 "The Qualcomm package for 8xx: the fallback.",
                 "Paket Qualcomm untuk 8xx: cadangannya.", false, false, ""}};
      }
      // The 710/720/722/732/735 are the odd 7xx chips: Mesa 27 carries their support upstream, so StevenMXZ's
      // Mesa 27 build is the pick there (ARMSX2's Turnip is the alternative in the report).
      const bool edge = adreno_model == 710 || adreno_model == 720 || adreno_model == 722 ||
                        adreno_model == 732 || adreno_model == 735;
      if (edge) {
        return {{"StevenMXZ/Adreno-Tools-Drivers", "Turnip_", "", ".zip", "StevenMXZ Turnip",
                 "Mesa 27: the 710/720 support is upstream there.",
                 "Mesa 27: dukungan 710/720 sudah ada di hulu sana.", true, false, ""},
                {"StevenMXZ/Adreno-Tools-Drivers", "v", "886", ".zip", "Qualcomm",
                 "The Qualcomm package for 7xx (Android 13 or newer): the fallback.",
                 "Paket Qualcomm untuk 7xx (Android 13 atau lebih baru): cadangannya.", false, false, ""}};
      }
      std::vector<FeedSource> out = {{"bmdhacks/armsx2-turnip", "turnip-", "", "-android.zip", "ARMSX2 Turnip",
                                       "ARMSX2's own Turnip, with its own patches.",
                                       "Turnip buatan ARMSX2 sendiri, dengan patch-nya sendiri.", true, false, ""}};
      if (adreno_model >= 700)  // 7xx only: v886.6 is a 7xx package; 6xx has no Qualcomm pack here
        out.push_back({"StevenMXZ/Adreno-Tools-Drivers", "v", "886", ".zip", "Qualcomm",
                       "The Qualcomm package for 7xx (Android 13 or newer): the fallback.",
                       "Paket Qualcomm untuk 7xx (Android 13 atau lebih baru): cadangannya.", false, false, ""});
      return out;
    }
    case GpuFamily::kMali: {
      // Two channels: MaliSX2 (ARMSX2's own, recommended where ARMSX2 offers it) and PanVK (Mesa's full
      // driver, Vulkan 1.4, the widest coverage — the pick where MaliSX2 is not offered, and the fallback
      // where it misbehaves).
      std::vector<FeedSource> out;
      if (MaliSupported(mali_model)) {
        out.push_back({"bmdhacks/malisx2", "malisx2-", "", ".zip", "MaliSX2",
                       "Written for Mali phones; Vulkan 1.3 on G57 and newer.",
                       "Ditulis untuk HP Mali; Vulkan 1.3 di G57 ke atas.", true, false, ""});
      } else if (MaliDriverSupports(mali_model)) {
        out.push_back({"bmdhacks/malisx2", "malisx2-", "", ".zip", "MaliSX2",
                       "The driver lists this GPU, but ARMSX2 has not offered it yet — untested there.",
                       "Driver ini mencantumkan GPU ini, tapi ARMSX2 belum menawarkannya — belum teruji di sana.", false, false, ""});
      }
      if (PanvkSupported(mali_model)) {
        out.push_back({"JimVulkan/mali-panvk", "mali-panvk-", "", ".zip", "PanVK (JimVulkan)",
                       "Mesa's full PanVK driver; Vulkan 1.4, the widest Mali coverage.",
                       "Driver PanVK lengkap dari Mesa; Vulkan 1.4, cakupan Mali terluas.",
                       !MaliSupported(mali_model), false, ""});
      }
      return out;
    }
    case GpuFamily::kXclipse:
      // Two channels, both experimental — the system driver stays recommended on Xclipse. MdiEx (Avavo),
      // shipped in the ExynosTools releases: one pack per chip (2200, 2400, 2600, Native). RADV Xclipse
      // (JimVulkan): Mesa's RADV driver for Xclipse, Vulkan 1.4, Android 14 or newer; the Wayland and glibc
      // builds of the same release are not Android driver packs, so they are excluded.
      return {{"WearyConcern1165/ExynosTools", "MdiEx_", "", ".zip", "MdiEx",
               "One pack per chip — pick the one matching this phone's chip. Experimental.",
               "Satu paket per chip — pilih yang cocok dengan chip HP ini. Eksperimental.", false, true, ""},
              {"JimVulkan/radv-xclipse", "radv-xclipse-", "", ".zip", "RADV Xclipse",
               "Mesa's RADV driver for Xclipse; Vulkan 1.4. Android 14 or newer. Experimental.",
               "Driver RADV Mesa untuk Xclipse; Vulkan 1.4. Android 14 atau lebih baru. Eksperimental.", false, false,
               "wayland,glibc"}};
    default:
      return {};
  }
}

// The recommendation line for the phone's GPU, shown above the list. `ind` picks the Indonesian
// wording (v0.6.2: the launcher follows the language); the default keeps English for other callers.
inline std::string FamilyNote(GpuFamily family, int adreno_model, int mali_model, bool ind = false) {
  switch (family) {
    case GpuFamily::kAdreno:
      if (adreno_model >= 800)
        return ind ? "ARMSX2 mengarahkan Adreno 8xx ke build Turnip StevenMXZ; paket Qualcomm adalah cadangannya."
                   : "ARMSX2 points Adreno 8xx at StevenMXZ's Turnip builds; the Qualcomm package is the fallback.";
      if (adreno_model == 710 || adreno_model == 720 || adreno_model == 722 || adreno_model == 732 || adreno_model == 735)
        return ind ? "Turnip Mesa 27 StevenMXZ adalah pilihan untuk GPU ini — paket pertama di bawah."
                   : "StevenMXZ's Mesa 27 Turnip is the pick for this GPU — the first pack below.";
      return ind ? "ARMSX2 merekomendasikan Turnip untuk GPU ini — paket pertama di bawah."
                 : "ARMSX2 recommends Turnip for this GPU — the first pack below.";
    case GpuFamily::kMali: {
      if (MaliSupported(mali_model))
        return PanvkSupported(mali_model)
                   ? (ind ? "MaliSX2 ditulis untuk GPU ini — direkomendasikan. PanVK adalah driver Mesa yang lebih lengkap kalau MaliSX2 bermasalah."
                          : "MaliSX2 is written for this GPU — recommended. PanVK is the more complete Mesa driver if it misbehaves.")
                   : (ind ? "MaliSX2 ditulis untuk GPU ini — direkomendasikan."
                          : "MaliSX2 is written for this GPU — recommended.");
      if (MaliDriverSupports(mali_model))
        return PanvkSupported(mali_model)
                   ? (ind ? "MaliSX2 mencantumkan GPU ini tapi ARMSX2 belum menawarkannya — PanVK mencakupnya, dan direkomendasikan."
                          : "MaliSX2 lists this GPU but ARMSX2 has not offered it yet — PanVK covers it, and is recommended.")
                   : (ind ? "MaliSX2 mencantumkan GPU ini tapi ARMSX2 belum menawarkannya — belum teruji di sana."
                          : "MaliSX2 lists this GPU but ARMSX2 has not offered it yet — untested there.");
      if (PanvkSupported(mali_model))
        return ind ? "PanVK mencakup GPU ini — direkomendasikan." : "PanVK covers this GPU — recommended.";
      return ind ? "Tidak ada paket driver untuk GPU ini — driver sistem tetap dipakai."
                 : "No driver pack for this GPU — the system driver stays.";
    }
    case GpuFamily::kXclipse:
      return ind ? "Driver sistem direkomendasikan di Xclipse — paket di bawah untuk dicoba-coba. RADV butuh Android 14 atau lebih baru."
                 : "The system driver is recommended on Xclipse — the packs below are to experiment with. RADV needs Android 14 or newer.";
    case GpuFamily::kPowerVR:
      return ind ? "Tidak ada driver kustom untuk PowerVR — driver sistem tetap dipakai."
                 : "No custom driver for PowerVR — the system driver stays.";
    default:
      return ind ? "GPU ini tidak punya paket driver dalam daftar — driver sistem tetap dipakai."
                 : "This GPU has no driver pack in the list — the system driver stays.";
  }
}

// One pack the feed offers.
struct Offer {
  std::string repo, name, version, asset, url, sha256, note;
  std::string note_id;  // v0.6.2: the source's note in Indonesian (copied from FeedSource::note_id)
  bool recommended = false;
};

// The GitHub API address for a source's releases (newest first).
inline std::string FeedUrl(const std::string& repo) {
  return "https://api.github.com/repos/" + repo + "/releases?per_page=5";
}

namespace detail {

inline bool StartsWith(const std::string& s, const std::string& p) {
  return p.empty() || (s.size() >= p.size() && s.compare(0, p.size(), p) == 0);
}
inline bool EndsWith(const std::string& s, const std::string& p) {
  return p.empty() || (s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0);
}

// True when `name` holds any of the comma-separated substrings in `excludes` ("" = none).
inline bool HasExcluded(const std::string& name, const std::string& excludes) {
  size_t pos = 0;
  while (pos <= excludes.size()) {
    const size_t comma = excludes.find(',', pos);
    const std::string token = excludes.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
    if (!token.empty() && name.find(token) != std::string::npos) return true;
    if (comma == std::string::npos) break;
    pos = comma + 1;
  }
  return false;
}

// The SHA-256 printed next to a file name in release notes (MaliSX2 prints "`file.zip` sha256 `hex`", RADV
// prints "SHA-256: `hex`" after the file). Every mention of the file is tried — the hash often sits in a
// checksums table at the bottom, far from the download table. Empty when the notes carry none; the download
// then leans on DriverImport's checks and the driver trial.
inline std::string Sha256InNotes(const std::string& body, const std::string& asset) {
  size_t at = 0;
  while ((at = body.find(asset, at)) != std::string::npos) {
    // Normalize the window: drop '-' (so "SHA-256" reads "SHA256") and lowercase, so "sha256", "SHA256" and
    // "SHA-256" all match. The hash itself holds no '-'.
    std::string norm;
    const std::string window = body.substr(at, 600);
    norm.reserve(window.size());
    for (char c : window) {
      if (c == '-') continue;
      if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
      norm.push_back(c);
    }
    const size_t sha = norm.find("sha256");
    if (sha != std::string::npos) {
      for (size_t i = sha + 6; i + 64 <= norm.size(); ++i) {
        bool hex = true;
        for (size_t j = 0; j < 64; ++j) {
          const char c = norm[i + j];
          if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) { hex = false; break; }
        }
        if (hex) return norm.substr(i, 64);
      }
    }
    at += asset.size();
  }
  return {};
}

}  // namespace detail

// The offers in `body` (a GitHub /releases list) for `sources` (the sources of the one repo this body came from):
// the newest release carrying an asset for each source, newest match first. A source with all_assets (MdiEx)
// yields one offer per matching asset.
inline std::vector<Offer> OffersFromReleases(const std::string& body, const std::vector<FeedSource>& sources) {
  std::vector<Offer> out;
  nlohmann::json list;
  try {
    list = nlohmann::json::parse(body);
  } catch (...) {
    return out;
  }
  if (!list.is_array() || sources.empty()) return out;
  for (const auto& release : list) {
    if (!release.is_object() || !release.contains("assets") || !release["assets"].is_array()) continue;
    const std::string tag = release.value("tag_name", std::string());
    const std::string notes = release.value("body", std::string());
    for (const FeedSource& source : sources) {
      if (!source.all_assets) {
        bool done = false;
        for (const Offer& o : out)
          if (o.name == source.name) done = true;
        if (done) continue;
      }
      for (const auto& asset : release["assets"]) {
        const std::string name = asset.value("name", std::string());
        const std::string url = asset.value("browser_download_url", std::string());
        if (name.empty() || url.empty()) continue;
        if (!detail::StartsWith(name, source.asset_prefix)) continue;
        if (source.asset_contains[0] != '\0' && name.find(source.asset_contains) == std::string::npos) continue;
        if (detail::HasExcluded(name, source.asset_excludes)) continue;
        if (!detail::EndsWith(name, source.asset_suffix)) continue;
        Offer o;
        o.repo = source.repo;
        o.name = source.name;
        o.version = tag;
        o.asset = name;
        o.url = url;
        o.sha256 = detail::Sha256InNotes(notes, name);
        o.note = source.note;
        o.note_id = source.note_id;
        o.recommended = source.recommended;
        out.push_back(std::move(o));
        if (!source.all_assets) break;
      }
    }
  }
  return out;
}

}  // namespace wwe2k14::driver_feed
