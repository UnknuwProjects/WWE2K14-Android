// Copyright (c) 2026 UnknuwProjects
// SPDX-License-Identifier: GPL-3.0-or-later
// wwe2k14 launcher - the Indonesian string pack's install (Phase 2, distribution).
//
// The GetString hook (src\indonesian_strings.h) serves Indonesian from the player's own pac\string.pac, but only
// when that file carries the slot-09 tables (SDB entries "0009".."5009"); a stock string.pac has none. This header is
// the install that puts them there, shared by the phone launcher and the PC launcher. It is std only plus the
// importer's pac readers and writers (src\importer\pack_io.h): no game runtime, no platform code, so both launchers
// include it and the PC test build of the phone launcher gets it too.
//
// Why the pack is built on the device instead of shipped or downloaded: a repacked string.pac is ~7.6 MB of the
// game's own data (every shipped entry byte-identical), and this repo ships no game files; the only thing that ships
// is the translations themselves, as a small payload (assets\launcher\indonesian_strings.bin, built from the
// translation CSV by tools\indonesian\build_payload.py). The launcher reads the player's stock string.pac, mirrors
// each group's slot-00 table with the payload's Indonesian text substituted per id (English where the payload has
// none, the way the repacker does it), and writes the repacked file next to it. Building from the player's own file
// also means a stock file that differs from ours - another region or disc revision - still works, as long as it is a
// plain EPAC pac with the slot-00 tables; nothing here assumes our exact stock bytes.
//
// When: at PLAY, in the launcher's launch path (the phone's Play, the PC's StartGame), never when the language is
// picked - the game folder can change between the pick and the play, and the install is re-checked every launch.
// What it does, in order:
//   * the language picked is Indonesian: install when needed, then play. Already installed (the stock backup is
//     there and the file carries all fifteen slot-09 entries) costs nothing. A damaged install - slot-09 entries
//     present but unreadable, or the file half-written by a killed run - is rebuilt from the stock backup; when the
//     backup is gone or wrong, from the file itself with the slot-09 entries stripped out (the shipped entries are
//     untouched by an install, so stripping rebuilds the stock file).
//   * anything else picked: the stock file goes back when an install is in place (the backup, or the same stripping
//     when the backup is gone). The game never sees a half-installed file: the new file is written to string.pac.part
//     first and renamed over the old one, and the backup is made before anything is written.
//   * a disc image (.iso) is never written: the install refuses with a line telling the player the extracted game
//     folder is needed. An ISO is only ever read, never modified.
// A failure never leaves a broken game and never stops the play: the stock file stays as it is, the launch goes on
// in English this time, and the note says why (the saved language stays Indonesian, so the next PLAY tries again).
// The install's state lives entirely in the game folder, next to the file it guards: string.pac.stock is the stock
// file, and its presence means "Indonesian is installed". No settings key, no marker file elsewhere, so a game
// folder copied or moved carries its own state with it.
//
// One deliberate difference from the Python repacker (tools\indonesian\repack_string_pac.py): the repacker appends
// the new sectors after the file and grows data_size to cover the packer's stamp sector; this writer reuses the
// importer's WritePac, which lays the entries out in directory order and keeps the stamp sector as the trailer after
// the data area. The shipped entries keep their bytes at their offsets either way - the stock pac's layout is already
// in directory order at 2 KB boundaries, so WritePac reproduces it exactly - and the stamp bytes stay in the file.
// The new ZLIB leaves are compressed by the importer's own deflate (fixed Huffman, 0x789c header) where the repacker
// used zlib level 9 (0x78da); both are plain zlib streams, and the host reader raw-inflates past the header either
// way. Whether the game's own reader accepts the repacked file at all is still unproven either way (Phase 1 report
// section 5); this writer only narrows what changes about the file.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "../importer/pack_io.h"

namespace launcher::indonesian {

namespace fs = std::filesystem;

// The user_language id for Indonesian (src\indonesian_strings.h: the game itself shows English for 16, the hook
// answers the slot-09 tables). 1 is the English the game falls back to when an install cannot be made.
inline constexpr int kLanguageId = 16;
inline constexpr int kFallbackLanguageId = 1;

// The shipped translations, and the game file they go into. The payload is an APK asset on the phone
// (assets\launcher\indonesian_strings.bin, copied by tools\android\build_apk.ps1) and a file beside the PC
// launcher's exe; the launchers load it, this header only reads its bytes.
inline constexpr const char* kPayloadFile = "indonesian_strings.bin";
inline constexpr const char* kPayloadMagic = "INDOSTR1";
inline constexpr uint32_t kPayloadVersion = 1;
inline constexpr const char* kPacName = "string.pac";
inline constexpr const char* kBackupName = "string.pac.stock";  // the stock file, kept beside the installed one
inline constexpr const char* kPartSuffix = ".part";

// The groups that carry a slot-09 table (the repacker's fifteen: 00-09, 11-14, 50).
inline constexpr int kGroups[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 12, 13, 14, 50};

// ------------------------------------------------------------------ the payload
// id -> Indonesian text (UTF-8, no NUL: the table builder adds the terminator).
struct Payload {
  std::map<uint32_t, std::string> strings;
};

// The payload's bytes: magic, u32 version, u32 count, then count records (u32 id, u32 offset, u32 length into the
// blob that follows) and the blob. Bounds-checked throughout; an empty file is not a payload, a zero count is (no
// translations shipped yet - the caller treats it as "not in this build").
inline bool ReadPayload(const std::vector<uint8_t>& bytes, Payload& out, std::string& error) {
  out = {};
  if (bytes.size() < 16 || std::memcmp(bytes.data(), kPayloadMagic, 8) != 0)
    return error = "not an Indonesian strings file", false;
  const uint32_t version = importer::io::L32(bytes.data() + 8), count = importer::io::L32(bytes.data() + 12);
  if (version != kPayloadVersion) return error = "version " + std::to_string(version) + " (want 1)", false;
  if (count > 1000000 || bytes.size() < 16 + 12ull * count) return error = "record table runs past the file", false;
  const size_t blob = 16 + 12 * size_t(count);
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* r = bytes.data() + 16 + 12 * size_t(i);
    const uint32_t id = importer::io::L32(r), off = importer::io::L32(r + 4), len = importer::io::L32(r + 8);
    if (uint64_t(off) + len > bytes.size() - blob) return error = "a string runs past the file", false;
    if (len == 0) continue;  // an empty text means "not translated": the repack falls back to English
    const std::string text(reinterpret_cast<const char*>(bytes.data()) + blob + off, len);
    if (text.find('\0') != std::string::npos) return error = "a string holds a NUL byte", false;
    if (!out.strings.emplace(id, text).second) return error = "id " + std::to_string(id) + " twice", false;
  }
  return true;
}

// A whole file's bytes (empty when it is missing or unreadable).
inline std::vector<uint8_t> ReadFileBytes(const fs::path& p) {
  std::ifstream f(p, std::ios::binary | std::ios::ate);
  if (!f) return {};
  const std::streamoff n = f.tellg();
  if (n < 0 || n > (256ll << 20)) return {};
  std::vector<uint8_t> bytes;
  bytes.resize(size_t(n));
  f.seekg(0);
  return f.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size())) ? bytes
                                                                                       : std::vector<uint8_t>{};
}

// `bytes` beside `p` as p.part, then renamed over it: a kill mid-write leaves the old file and a stale .part, never
// a half-written file. "" or why it could not be written.
inline std::string WriteFileAtomic(const fs::path& p, const std::vector<uint8_t>& bytes, std::string& error) {
  error.clear();
  const fs::path tmp = fs::path(p.string() + kPartSuffix);
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) return error = "could not write in " + p.parent_path().string();
    f.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    if (!f) return error = "could not write " + p.filename().string();
  }
  std::error_code ec;
  fs::rename(tmp, p, ec);
  if (ec) {
    fs::remove(tmp, ec);
    return error = "could not replace " + p.filename().string() + " (" + ec.message() + ")";
  }
  return error;
}

// ------------------------------------------------------------------ the pac
// A plain EPAC pac (never XCTD: the stock string.pac is plain, and this writer cannot write XCTD).
inline bool ParsePac(const std::vector<uint8_t>& bytes, importer::io::Pac& pac, std::string& error) {
  if (bytes.size() >= 16 && bytes[0] == 0x0F && bytes[1] == 0xF5 && bytes[2] == 0x12 && bytes[3] == 0xED)
    return error = "packed (XCTD): this install only handles a plain string.pac", false;
  if (!importer::io::ReadPac(bytes, pac, error)) return false;
  return true;
}

inline std::string GroupSlot(int group, int slot) {
  char name[8];
  std::snprintf(name, sizeof(name), "%02d%02d", group, slot);
  return name;
}

inline importer::io::Entry* FindEntry(importer::io::Dir& dir, const std::string& name) {
  for (auto& e : dir.ents)
    if (importer::io::Trim(e.name) == name) return &e;
  return nullptr;
}

// Every slot-09 entry present, each a readable PACH with at least one leaf: the file an install leaves behind.
inline bool HasSlot09(const importer::io::Pac& pac) {
  const importer::io::Dir* sdb = nullptr;
  for (const auto& d : pac.dirs)
    if (d.tag == "SDB ") sdb = &d;
  if (!sdb) return false;
  for (const int g : kGroups) {
    const importer::io::Entry* ent = nullptr;
    for (const auto& e : sdb->ents)
      if (importer::io::Trim(e.name) == GroupSlot(g, 9)) ent = &e;
    if (!ent) return false;
    std::vector<importer::io::Leaf> leaves;
    if (!importer::io::ReadPach(importer::io::Blob(*sdb, *ent), leaves) || leaves.empty()) return false;
  }
  return true;
}
inline bool HasAnySlot09(const importer::io::Pac& pac) {
  for (const auto& d : pac.dirs) {
    if (d.tag != "SDB ") continue;
    for (const auto& e : d.ents)
      for (const int g : kGroups)
        if (importer::io::Trim(e.name) == GroupSlot(g, 9)) return true;
  }
  return false;
}

// Every shipped (non-slot-09) entry of `a` present in `b` with the same bytes: a backup from another game version,
// or a stock file an install has already changed, fails this.
inline bool SameShipped(const importer::io::Pac& a, const importer::io::Pac& b) {
  for (const auto& da : a.dirs) {
    const importer::io::Dir* db = nullptr;
    for (const auto& d : b.dirs)
      if (d.tag == da.tag) db = &d;
    if (!db) return false;
    for (const auto& ea : da.ents) {
      if (da.tag == "SDB ") {
        bool slot09 = false;
        for (const int g : kGroups)
          if (importer::io::Trim(ea.name) == GroupSlot(g, 9)) slot09 = true;
        if (slot09) continue;  // (a slot-09 entry is ours, not shipped: it is not compared)
      }
      const importer::io::Entry* eb = nullptr;
      for (const auto& e : db->ents)
        if (importer::io::Trim(e.name) == importer::io::Trim(ea.name)) eb = &e;
      if (!eb || importer::io::Blob(*db, *eb) != importer::io::Blob(da, ea)) return false;
    }
  }
  return true;
}

// A decoded leaf that holds a string table (u32 0, u32 count, then count records): the shape the loader checks too.
inline bool IsTable(const importer::io::Bytes& d, uint32_t& count) {
  count = 0;
  if (d.size() < 8 || importer::io::L32(d.data()) != 0) return false;
  count = importer::io::L32(d.data() + 4);
  return count <= 200000 && 8 + 12ull * count <= d.size();
}

// One string table rebuilt with the payload's text: the same record order and ids as the stock table, the payload's
// Indonesian where it has one, the stock English otherwise (per id, the way the repacker does it). The length counts
// the NUL, as the stock tables do.
inline bool RebuildTable(const importer::io::Bytes& dec, const Payload& payload, importer::io::Bytes& out,
                         std::string& error) {
  uint32_t count = 0;
  if (!IsTable(dec, count)) return error = "not a string table", false;
  struct Rec {
    uint32_t id;
    std::string text;
  };
  std::vector<Rec> recs;
  recs.reserve(count);
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* r = dec.data() + 8 + 12 * size_t(i);
    const uint32_t off = importer::io::L32(r), len = importer::io::L32(r + 4), id = importer::io::L32(r + 8);
    if (len == 0 || uint64_t(off) + len > dec.size())
      return error = "a string record lies outside its table", false;
    std::string text(reinterpret_cast<const char*>(dec.data()) + off, len - 1);  // (len counts the NUL)
    const auto it = payload.strings.find(id);
    if (it != payload.strings.end()) text = it->second;
    recs.push_back({id, std::move(text)});
  }
  out.clear();
  importer::io::P32(out, 0), importer::io::P32(out, count);
  uint32_t at = uint32_t(8 + 12 * recs.size());
  for (const auto& r : recs) {
    importer::io::P32(out, at), importer::io::P32(out, uint32_t(r.text.size()) + 1), importer::io::P32(out, r.id);
    at += uint32_t(r.text.size()) + 1;
  }
  for (const auto& r : recs) {
    out.insert(out.end(), r.text.begin(), r.text.end());
    out.push_back(0);
  }
  return true;
}

// The stock pac rebuilt from a file that already carries slot-09 entries: the shipped entries are untouched by
// an install, so dropping the slot-09 entries and writing the pac again gives the stock file back.
inline bool RebuildStock(const importer::io::Pac& cur, importer::io::Pac& stock, std::vector<uint8_t>& stock_bytes,
                         std::string& error) {
  stock = cur;
  importer::io::Dir* sdb = stock.FindDir("SDB ");
  if (!sdb) return error = "no SDB directory", false;
  sdb->ents.erase(std::remove_if(sdb->ents.begin(), sdb->ents.end(),
                                 [](const importer::io::Entry& e) {
                                   for (const int g : kGroups)
                                     if (importer::io::Trim(e.name) == GroupSlot(g, 9)) return true;
                                   return false;
                                 }),
                  sdb->ents.end());
  stock_bytes = importer::io::WritePac(stock);
  if (stock_bytes.empty()) return error = "the directory grew past its room", false;
  return true;
}

// The stock pac with the fifteen slot-09 entries built from its slot-00 tables (any slot-09 entries already there
// are dropped first: an install always rebuilds from slot 00, never from a previous slot 09).
inline bool BuildRepacked(importer::io::Pac stock, const Payload& payload, std::vector<uint8_t>& out,
                          std::string& error) {
  importer::io::Dir* sdb = stock.FindDir("SDB ");
  if (!sdb) return error = "no SDB directory", false;
  sdb->ents.erase(std::remove_if(sdb->ents.begin(), sdb->ents.end(),
                                 [](const importer::io::Entry& e) {
                                   for (const int g : kGroups)
                                     if (importer::io::Trim(e.name) == GroupSlot(g, 9)) return true;
                                   return false;
                                 }),
                  sdb->ents.end());
  // The TIME row ends the directory: a reader stops there, so the new entries go before it, never after it.
  // (Appending after TIME left the entries invisible to every reader that stops at TIME - the Python repacker
  // inserts before TIME for the same reason, and its verifier flags TIME no longer being last. No TIME row
  // means append at the end, the old behaviour.)
  size_t at = sdb->ents.size();
  for (size_t i = 0; i < sdb->ents.size(); ++i)
    if (importer::io::Trim(sdb->ents[i].name) == "TIME") {
      at = i;
      break;
    }
  for (const int g : kGroups) {
    const std::string src_name = GroupSlot(g, 0), dst_name = GroupSlot(g, 9);
    const importer::io::Entry* src = FindEntry(*sdb, src_name);
    if (!src) return error = "no SDB " + src_name + " in your string.pac", false;
    const importer::io::Bytes src_blob = importer::io::Blob(*sdb, *src);  // (copied: the entries move below)
    std::vector<importer::io::Leaf> leaves;
    if (!importer::io::ReadPach(src_blob, leaves)) return error = "SDB " + src_name + " is not a PACH", false;
    std::vector<importer::io::Leaf> built;
    for (const auto& leaf : leaves) {
      importer::io::Leaf next;
      next.id = leaf.id;
      if (leaf.raw.size() >= 16 && std::memcmp(leaf.raw.data(), "ZLIB", 4) == 0) {
        const importer::io::Bytes dec = importer::io::Decode(leaf.raw);
        uint32_t count = 0;
        if (IsTable(dec, count)) {
          importer::io::Bytes table;
          if (!RebuildTable(dec, payload, table, error)) return error = "SDB " + src_name + ": " + error, false;
          next.raw = importer::io::ZlibLeaf(table, importer::io::L32(leaf.raw.data() + 4));
        } else {
          next.raw = leaf.raw;  // a ZLIB leaf that is not a string table (an empty one): kept as it is
        }
      } else {
        next.raw = leaf.raw;
      }
      built.push_back(std::move(next));
    }
    importer::io::Entry ent;
    ent.name = dst_name;
    ent.blob = importer::io::WritePach(built);
    sdb->ents.insert(sdb->ents.begin() + ptrdiff_t(at), std::move(ent));
    ++at;  // the next group goes after this one, TIME stays last
  }
  out = importer::io::WritePac(stock);
  if (out.empty()) return error = "the directory grew past its room", false;
  return true;
}

// A decoded table's record ids in order, the shape the loader reads: u32 0, u32 count, then count records of
// (u32 offset, u32 length, u32 id). Empty when the bytes are not a table.
inline std::vector<uint32_t> TableIds(const importer::io::Bytes& d) {
  uint32_t count = 0;
  if (!IsTable(d, count)) return {};
  std::vector<uint32_t> ids;
  ids.reserve(count);
  for (uint32_t i = 0; i < count; ++i)
    ids.push_back(importer::io::L32(d.data() + 8 + 12 * size_t(i) + 8));
  return ids;
}

// The repacked bytes checked before they touch the game folder: they parse, every shipped entry is byte-identical
// to the stock pac's, and all fifteen slot-09 entries are there and readable.
inline bool VerifyRepacked(const importer::io::Pac& stock, const std::vector<uint8_t>& bytes, std::string& error) {
  importer::io::Pac out;
  if (!ParsePac(bytes, out, error)) return error = "the rebuilt file does not parse (" + error + ")", false;
  if (!SameShipped(stock, out)) return error = "a shipped entry changed in the rebuild", false;
  size_t sdb_stock = 0, sdb_out = 0;
  for (const auto& d : stock.dirs)
    if (d.tag == "SDB ") sdb_stock = d.ents.size();
  for (const auto& d : out.dirs)
    if (d.tag == "SDB ") sdb_out = d.ents.size();
  if (sdb_out != sdb_stock + std::size(kGroups)) return error = "the rebuilt directory lost entries", false;
  if (!HasSlot09(out)) return error = "a slot-09 entry is missing or unreadable in the rebuild", false;
  // TIME ends the directory: a reader stops there, so TIME must stay the last row and every slot-09 entry must
  // sit before it. (A build that appended the entries after TIME passed HasSlot09 - this reader counts rows -
  // while staying invisible to every reader that stops at TIME.)
  const importer::io::Dir* out_sdb = nullptr;
  for (const auto& d : out.dirs)
    if (d.tag == "SDB ") out_sdb = &d;
  if (!out_sdb) return error = "the rebuilt file lost its SDB directory", false;
  if (out_sdb->ents.empty() || importer::io::Trim(out_sdb->ents.back().name) != "TIME")
    return error = "TIME is no longer the last directory row in the rebuild", false;
  // Every rebuilt leaf must decode the way the loader accepts it: a table leaf of slot 00 must come back as a
  // table with the same record ids, a leaf the builder kept as it is must be byte-identical to its source.
  // (The stock slot-00 leaves are all tables - 41 of them, none copied - so this cannot false-fail on the
  // stock file; a non-table leaf on another game version still passes when copied untouched.)
  const importer::io::Dir* stock_sdb = nullptr;
  for (const auto& d : stock.dirs)
    if (d.tag == "SDB ") stock_sdb = &d;
  if (!stock_sdb) return error = "the stock file lost its SDB directory", false;
  for (const int g : kGroups) {
    const importer::io::Entry* src = nullptr;
    const importer::io::Entry* dst = nullptr;
    for (const auto& e : stock_sdb->ents)
      if (importer::io::Trim(e.name) == GroupSlot(g, 0)) src = &e;
    for (const auto& e : out_sdb->ents)
      if (importer::io::Trim(e.name) == GroupSlot(g, 9)) dst = &e;
    if (!src || !dst) return error = "a slot-09 entry is missing in the rebuild", false;
    std::vector<importer::io::Leaf> src_leaves, dst_leaves;
    if (!importer::io::ReadPach(importer::io::Blob(*stock_sdb, *src), src_leaves) ||
        !importer::io::ReadPach(importer::io::Blob(*out_sdb, *dst), dst_leaves) ||
        src_leaves.size() != dst_leaves.size())
      return error = "a slot-09 entry does not mirror its slot-00 entry", false;
    for (size_t i = 0; i < src_leaves.size(); ++i) {
      if (src_leaves[i].id != dst_leaves[i].id)
        return error = "a slot-09 entry does not mirror its slot-00 entry", false;
      const importer::io::Bytes dec_src = importer::io::Decode(src_leaves[i].raw);
      const importer::io::Bytes dec_dst = importer::io::Decode(dst_leaves[i].raw);
      uint32_t count = 0;
      if (IsTable(dec_src, count)) {
        if (TableIds(dec_dst) != TableIds(dec_src))
          return error = "a rebuilt string table lost records", false;
      } else if (dst_leaves[i].raw != src_leaves[i].raw) {
        return error = "a copied leaf changed in the rebuild", false;
      }
    }
  }
  return true;
}

// ------------------------------------------------------------------ state
// What the game folder holds (a file check only: the backup's presence means "installed", the install always leaves
// one; a kill between the backup and the rename reads as installed and heals itself at the next PLAY).
// `game_root` here is the game folder itself - the folder holding default.xex and pac/ (on the phone the files
// root's game/ subfolder, 0/WWE2K14/game; on the PC default.xex's folder) - never the files root above it.
enum class State { kNoGameFolder, kNoStringPac, kNotInstalled, kInstalled };
inline State Check(const fs::path& game_root) {
  std::error_code ec;
  if (game_root.empty() || !fs::is_directory(game_root, ec)) return State::kNoGameFolder;
  if (!fs::is_regular_file(game_root / "pac" / kPacName, ec)) return State::kNoStringPac;
  return fs::is_regular_file(game_root / "pac" / kBackupName, ec) ? State::kInstalled : State::kNotInstalled;
}

// ------------------------------------------------------------------ the install
struct Outcome {
  bool ready = false;  // the game folder matches `want`: play on (in English when !ready and want was Indonesian)
  std::string note;    // one line for the player when something did not go as asked ("" = nothing to say)
};

// Brings the game folder to `want` (true = Indonesian installed, false = the stock file back). `payload_bytes` is
// the shipped translations (only read when want is true). Never throws, never leaves a half-written file, and a
// failure always leaves the stock file playable in English.
inline Outcome Ensure(const fs::path& game_root, const std::vector<uint8_t>& payload_bytes, bool want) {
  Outcome o;
  const fs::path dir = game_root / "pac";
  const fs::path pac = dir / kPacName, backup = dir / kBackupName, part = fs::path(pac.string() + kPartSuffix);
  std::error_code ec;
  fs::remove(part, ec);  // a stale .part from a killed run never blocks anything
  const bool have_backup = fs::is_regular_file(backup, ec);
  if (!want) {
    if (!have_backup) {
      // No backup: the file is stock already - unless it carries slot-09 entries from a hand install, in which
      // case the stock file is rebuilt from it the same way (the game still plays in English either way).
      const std::vector<uint8_t> cur_bytes = ReadFileBytes(pac);
      importer::io::Pac cur;
      std::string err;
      if (!cur_bytes.empty() && ParsePac(cur_bytes, cur, err) && HasAnySlot09(cur)) {
        importer::io::Pac stock;
        std::vector<uint8_t> stock_bytes;
        if (!RebuildStock(cur, stock, stock_bytes, err) ||
            !WriteFileAtomic(pac, stock_bytes, err).empty()) {
          o.ready = true;
          o.note = "the stock string.pac could not be put back (" + err +
                   "): the Indonesian file stays, the game still plays in English";
          return o;
        }
      }
      o.ready = true;
      return o;
    }
    // The stock file back from the backup (checked first: it must be a plain stock pac, or the game keeps the
    // installed file and plays in English - never a guess at what the stock file was).
    const std::vector<uint8_t> stock_bytes = ReadFileBytes(backup);
    importer::io::Pac stock;
    std::string err;
    if (stock_bytes.empty() || !ParsePac(stock_bytes, stock, err) || HasAnySlot09(stock)) {
      o.ready = true;
      o.note = "the stock string.pac could not be put back (its backup is damaged): the Indonesian file stays, the game still plays in English";
      return o;
    }
    if (!WriteFileAtomic(pac, stock_bytes, err).empty()) {
      o.ready = true;
      o.note = "the stock string.pac could not be put back (" + err + "): the Indonesian file stays, the game still plays in English";
      return o;
    }
    fs::remove(backup, ec);
    o.ready = true;
    return o;
  }

  Payload payload;
  std::string err;
  if (!ReadPayload(payload_bytes, payload, err)) {
    o.note = "the Indonesian text file is damaged (" + err + "): playing in English";
    return o;
  }
  if (payload.strings.empty()) {
    o.note = "Bahasa Indonesia text isn't in this build yet: playing in English";
    return o;
  }
  // Room for the backup (the stock file) and the repacked file beside it.
  if (const auto space = fs::space(game_root, ec); !ec && space.available < (64ull << 20)) {
    o.note = "not enough free storage for the Indonesian pack (it needs about 16 MB): playing in English";
    return o;
  }
  const std::vector<uint8_t> cur_bytes = ReadFileBytes(pac);
  if (cur_bytes.empty()) {
    o.note = "your game files have no pac\\string.pac: playing in English";
    return o;
  }
  importer::io::Pac cur;
  if (!ParsePac(cur_bytes, cur, err)) {
    o.note = "pac\\string.pac could not be read (" + err + "): playing in English";
    return o;
  }
  if (HasSlot09(cur)) {
    if (!have_backup) {
      // Already installed, but by hand (no backup): rebuild the stock file from it and keep it as the backup, so
      // a later switch back to another language has something to restore. Best effort: the game plays fine
      // without it, and the next PLAY tries again.
      importer::io::Pac stock;
      std::vector<uint8_t> stock_bytes;
      std::string berr;
      if (RebuildStock(cur, stock, stock_bytes, berr)) {
        std::string werr;
        WriteFileAtomic(backup, stock_bytes, werr);
      }
    }
    o.ready = true;  // already installed
    return o;
  }
  // The stock file to build from: the current file when it is stock, the backup when the current file already
  // carries slot-09 entries (a damaged install, or a hand-installed one), and the current file with its slot-09
  // entries stripped when the backup is gone or from another game version.
  importer::io::Pac stock;
  std::vector<uint8_t> stock_bytes;
  if (HasAnySlot09(cur)) {
    if (have_backup) {
      const std::vector<uint8_t> b = ReadFileBytes(backup);
      importer::io::Pac bp;
      std::string berr;
      if (!b.empty() && ParsePac(b, bp, berr) && !HasAnySlot09(bp) && SameShipped(cur, bp)) {
        stock_bytes = b;
        stock = std::move(bp);
      }
    }
    if (stock_bytes.empty()) {
      // The backup is gone or from another game version: rebuild the stock file from the current one.
      if (!RebuildStock(cur, stock, stock_bytes, err)) {
        o.note = "pac\\string.pac could not be rebuilt from its own shipped entries: playing in English";
        return o;
      }
      // The stripped file is the stock file now: keep it as the backup too, so the next restore has one.
      if (!WriteFileAtomic(backup, stock_bytes, err).empty()) {
        o.note = "the stock string.pac could not be backed up (" + err + "): playing in English";
        return o;
      }
    }
  } else {
    stock = cur;
    stock_bytes = cur_bytes;
    if (!have_backup && !WriteFileAtomic(backup, stock_bytes, err).empty()) {
      o.note = "the stock string.pac could not be backed up (" + err + "): playing in English";
      return o;
    }
  }
  std::vector<uint8_t> rebuilt;
  if (!BuildRepacked(stock, payload, rebuilt, err)) {
    o.note = "the Indonesian pack could not be built (" + err + "): playing in English";
    return o;
  }
  if (!VerifyRepacked(stock, rebuilt, err)) {
    o.note = "the Indonesian pack did not check out (" + err + "): playing in English";
    return o;
  }
  if (!WriteFileAtomic(pac, rebuilt, err).empty()) {
    o.note = "the Indonesian pack could not be written (" + err + "): playing in English";
    return o;
  }
  o.ready = true;
  return o;
}

// ------------------------------------------------------------------ the language flag
inline constexpr std::string_view kUserLanguageFlag = "--user_language=";

// The last --user_language= value a command line carries, read as the game reads it; -1 when it has none.
inline int LanguageInArgs(std::string_view args) {
  const size_t at = args.rfind(kUserLanguageFlag);
  if (at == std::string_view::npos) return -1;
  return std::atoi(std::string(args.substr(at + kUserLanguageFlag.size(), 8)).c_str());
}

// The command line with every --user_language= taken out and `id` put at the end (the one value the game sees),
// mirroring SetLogoSlotsInArgs for the logo slot flag.
inline std::string SetLanguageInArgs(std::string args, int id) {
  for (size_t at = args.find(kUserLanguageFlag); at != std::string::npos; at = args.find(kUserLanguageFlag, at)) {
    size_t end = args.find(' ', at);
    end = end == std::string::npos ? args.size() : end + 1;  // (the token and the space after it)
    if (end == args.size() && at > 0 && args[at - 1] == ' ') --at;  // (the last token: the space before it)
    args.erase(at, end - at);
  }
  return args + (args.empty() ? "" : " ") + std::string(kUserLanguageFlag) + std::to_string(id);
}

}  // namespace launcher::indonesian
