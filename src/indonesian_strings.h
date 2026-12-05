// Copyright (c) 2026 UnknuwProjects
// SPDX-License-Identifier: GPL-3.0-or-later
// wwe2k14 - Indonesian text (Phase 1): the host-served sixth language.
//
// Why a host table, and why id 16: the game only maps five user_language ids to its own string slots
// (1 English, 3 German, 4 French, 5 Spanish, 6 Italian); every other id falls back to English in the game
// itself (probed in runs 2409-2419: 2, 7, 9, 11, 12 and 16 show English; launcher_core.h AutoLanguage).
// Id 16 is unused anywhere as a language id, so picking it means everything the game reads directly —
// anything that does not go through the GetString hook — stays English, and only the strings the hook
// answers come back Indonesian. The table comes from the translation file first: the launcher copies the
// shipped payload (assets\launcher\indonesian_strings.bin) into the files folder and hands its host path to
// the game (--wwe2k14_indonesian_strings), so Indonesian works whether the game files are an extracted folder
// or a disc image - the game files themselves are never touched. Only when the launcher sent no file (an older
// launcher, or a build without the payload) does the table come from the player's pac\string.pac as new SDB
// entries "0009".."5009" (one per group, same table format as slot 00), written by the repacker; a stock
// string.pac has no slot-09 entries, so the table is empty and every lookup falls through to the game's
// English. Either way the table is loaded once, lazily, on the first Indonesian lookup (a mutex guards the
// load; the GetString hook runs on guest threads). A missing file, a missing SDB directory, or missing slot-09
// entries is not an error — it just means "no Indonesian strings". A slot-09 entry that is present but
// damaged is skipped with a warning, so one bad group cannot take the other fourteen down. The parse
// mirrors UiAssets::LoadStrings (renderer_scene/ui_assets.cpp): whole-file XCTD unpack, EPAC directory,
// PACH leaves, ZLIB decode, the same record checks, first hit wins per id.
#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "game_files.h"
#include "importer/pack_io.h"
#include "indonesian_payload.h"
#include "xctd_file.h"

namespace wwe2k14::indonesian_strings {

// The user_language id for Indonesian: unused by the game, probed to show English on its own
// (see the header comment), so the game itself never serves a wrong language for it.
inline constexpr int kLanguageId = 16;

// The runtime's user_language (the launcher passes --user_language=<id>; the host answers XGetLanguage
// with it). Read fresh each call: the tester-check profile can re-pin it after startup (xdet_check.h).
inline int UserLanguage() { return std::atoi(rex::cvar::GetFlagByName("user_language").c_str()); }
inline bool Enabled() { return UserLanguage() == kLanguageId; }

inline std::mutex g_load_mutex;
inline bool g_loaded = false;
inline std::map<uint32_t, std::string> g_strings;  // id -> Indonesian text (host bytes, UTF-8 like the game's tables)

// The translation file the launcher hands the table in: --wwe2k14_indonesian_strings=<host path> (the
// launcher's GameArgs; the same flag-by-name read as user_language, no cvar of its own - the launcher sets it,
// the game never needs a default for it). Empty = the launcher sent none: the slot-09 tables are the table.
inline std::string PayloadPath() { return rex::cvar::GetFlagByName("wwe2k14_indonesian_strings"); }

// The payload file's bytes into the table. False when it is missing, unreadable, or damaged - the caller falls
// back to the slot-09 tables, so a bad file never stops the game. (A whole file's bytes, bounded: the payload
// ships under 1 MB, so 16 MB is far past anything real.)
inline bool LoadPayload(const std::string& path) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f) return false;
  const std::streamoff n = f.tellg();
  if (n <= 0 || n > (16ll << 20)) return false;
  std::vector<uint8_t> bytes;
  bytes.resize(size_t(n));
  f.seekg(0);
  if (!f.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size()))) return false;
  wwe2k14::indonesian_payload::Payload payload;
  std::string err;
  if (!wwe2k14::indonesian_payload::ReadPayload(bytes, payload, err)) {
    REXLOG_WARN("[wwe2k14][indonesian] the translation file {} is damaged ({}): falling back to pac\\string.pac",
                path, err);
    return false;
  }
  g_strings = std::move(payload.strings);
  return true;
}

// Loads the slot-09 tables once. Never fails startup: anything missing or damaged leaves the table
// (partly) empty, and lookups fall through to the game's English.
inline void Load() {
  std::lock_guard<std::mutex> lock(g_load_mutex);
  if (g_loaded) return;
  g_loaded = true;
  // One line per run: the language the game actually started with. If this is not 16, the hook is off
  // by design and every later line is English - the first thing to check in a report, before the table.
  REXLOG_INFO("[wwe2k14][indonesian] user_language={} (16 = Indonesian)", UserLanguage());
  // The translation file first: it works from a disc image too, where no repack can exist.
  if (const std::string path = PayloadPath(); !path.empty()) {
    if (LoadPayload(path)) {
      REXLOG_INFO("[wwe2k14][indonesian] {} Indonesian strings from the translation file {}", g_strings.size(),
                  path);
      return;
    }
    REXLOG_WARN("[wwe2k14][indonesian] the translation file {} could not be read: falling back to "
                "pac\\string.pac",
                path);
  }
  // The whole file through the game's own file system (GAME:), like the other host readers
  // (discord_status.h): a folder or a disc image, never the host folder directly.
  std::vector<uint8_t> raw(24u << 20);
  const size_t n = game_files::Read("game:\\pac\\string.pac", raw);
  raw.resize(n);
  if (raw.empty()) {
    REXLOG_WARN("[wwe2k14][indonesian] pac\\string.pac is missing or unreadable: no Indonesian strings");
    return;
  }
  std::vector<uint8_t> plain;
  if (wwe2k14::xctd::IsXctd(raw)) {
    std::string e;
    if (!wwe2k14::xctd::Unpack(raw, plain, e)) {
      REXLOG_WARN("[wwe2k14][indonesian] pac\\string.pac: {}: no Indonesian strings", e);
      return;
    }
  } else {
    plain = std::move(raw);
  }
  importer::io::Pac sp;
  std::string err;
  if (!importer::io::ReadPac(plain, sp, err)) {
    REXLOG_WARN("[wwe2k14][indonesian] pac\\string.pac: {}: no Indonesian strings", err);
    return;
  }
  importer::io::Dir* sdb = sp.FindDir("SDB ");
  if (!sdb) {
    REXLOG_WARN("[wwe2k14][indonesian] pac\\string.pac: no SDB directory: no Indonesian strings");
    return;
  }
  // One slot-09 entry per group (00-09, 11-14, 50): a stock string.pac has none of them, so this loop
  // simply finds nothing and the table stays empty.
  static constexpr int kGroups[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 12, 13, 14, 50};
  size_t entries = 0;
  for (const int g : kGroups) {
    char wanted[8];
    std::snprintf(wanted, sizeof(wanted), "%02d09", g);
    const importer::io::Entry* ent = nullptr;
    for (const importer::io::Entry& e : sdb->ents)
      if (importer::io::Trim(e.name) == wanted) ent = &e;
    if (!ent) continue;  // a stock string.pac: no Indonesian table for this group
    ++entries;
    std::vector<importer::io::Leaf> leaves;
    if (!importer::io::ReadPach(importer::io::Blob(*sdb, *ent), leaves)) {
      REXLOG_WARN("[wwe2k14][indonesian] SDB {} is not a PACH: skipped", wanted);
      continue;
    }
    for (const importer::io::Leaf& l : leaves) {
      if (l.raw.size() < 16 || std::memcmp(l.raw.data(), "ZLIB", 4) != 0) continue;
      const importer::io::Bytes d = importer::io::Decode(l.raw);
      if (d.size() < 8 || importer::io::L32(d.data()) != 0) continue;  // (a leaf can be an empty table)
      const uint32_t count = importer::io::L32(d.data() + 4);
      if (count > 200000 || 8 + 12ull * count > d.size()) {
        REXLOG_WARN("[wwe2k14][indonesian] SDB {}: a string table claims {} records: skipped", wanted, count);
        continue;
      }
      for (uint32_t i = 0; i < count; ++i) {
        const uint32_t off = importer::io::L32(d.data() + 8 + 12 * size_t(i)),
                       len = importer::io::L32(d.data() + 8 + 12 * size_t(i) + 4),
                       id = importer::io::L32(d.data() + 8 + 12 * size_t(i) + 8);
        if (uint64_t(off) + len > d.size() || len == 0) {
          REXLOG_WARN("[wwe2k14][indonesian] SDB {}: a string record lies outside its table: skipped", wanted);
          break;
        }
        if (g_strings.count(id)) continue;  // first hit wins, like LoadStrings
        g_strings.emplace(id, std::string(reinterpret_cast<const char*>(d.data()) + off, len - 1));  // (the length counts the NUL)
      }
    }
  }
  REXLOG_INFO("[wwe2k14][indonesian] {} Indonesian strings from {} slot-09 entries in pac\\string.pac",
              g_strings.size(), entries);
}

// The Indonesian text for `id`, or nullptr when the table has none (no translation file and a stock string.pac,
// or an id no translation covers): the caller falls through to the game's own answer.
inline const std::string* Lookup(uint32_t id) {
  Load();
  auto it = g_strings.find(id);
  // One line per run: the first lookup proves the hook is being called at all, and whether the table has
  // the id - a miss here with a full table means the game is not using the hook's answer.
  static std::atomic<bool> logged{false};
  if (!logged.exchange(true, std::memory_order_relaxed))
    REXLOG_INFO("[wwe2k14][indonesian] first lookup id {}: {}", id,
                it == g_strings.end() ? "miss (English)" : "hit");
  return it == g_strings.end() ? nullptr : &it->second;
}

}  // namespace wwe2k14::indonesian_strings
