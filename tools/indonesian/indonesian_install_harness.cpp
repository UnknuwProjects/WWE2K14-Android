// Host check for the Indonesian install (src/launcher/indonesian_install.h).
// Runs Ensure() on a COPY of the player's game folder and reports what happened, then reads the repacked
// file back the way the game's loader does (indonesian_strings.h Load) and counts the strings per group.
// Read-only against the real game data: the stock string.pac is copied to a scratch dir first; nothing
// under game_data/ is ever written. Usage:
//   indonesian_harness <stock string.pac> <indonesian_strings.bin> <scratch dir>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "launcher/indonesian_install.h"

namespace fs = std::filesystem;
namespace ii = launcher::indonesian;
namespace io = importer::io;

static std::vector<uint8_t> ReadAll(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
static uint64_t Fnv(const std::vector<uint8_t>& b) {
  uint64_t h = 1469598103934665603ull;
  for (uint8_t c : b) h = (h ^ c) * 1099511628211ull;
  return h;
}

// The loader's mirror (indonesian_strings.h Load): count the strings a slot-09 entry would serve.
static void CountGroup(const io::Dir& sdb, const char* name, size_t& strings, size_t& tables, size_t& bad) {
  for (const io::Entry& e : sdb.ents) {
    if (io::Trim(e.name) != name) continue;
    std::vector<io::Leaf> leaves;
    if (!io::ReadPach(io::Blob(sdb, e), leaves)) { ++bad; return; }
    for (const auto& leaf : leaves) {
      if (leaf.raw.size() < 16 || std::memcmp(leaf.raw.data(), "ZLIB", 4) != 0) continue;
      const io::Bytes dec = io::Decode(leaf.raw);
      uint32_t count = 0;
      if (!ii::IsTable(dec, count)) { ++bad; continue; }
      ++tables;
      strings += count;
    }
  }
}

int main(int argc, char** argv) {
  if (argc < 4 || argc > 5) {
    std::fprintf(stderr, "usage: %s <stock string.pac> <indonesian_strings.bin> <scratch dir> [keep]\n",
                 argv[0]);
    return 2;
  }
  const fs::path stock_pac = argv[1], payload_file = argv[2], scratch = argv[3];
  const fs::path game = scratch / "game", pac = game / "pac" / "string.pac";
  std::error_code ec;
  fs::create_directories(game / "pac", ec);
  fs::copy_file(stock_pac, pac, fs::copy_options::overwrite_existing, ec);
  if (ec) { std::fprintf(stderr, "copy failed: %s\n", ec.message().c_str()); return 2; }
  const std::vector<uint8_t> stock_bytes = ReadAll(pac);
  const std::vector<uint8_t> payload = ReadAll(payload_file);
  std::printf("stock %zu bytes (fnv %016llx), payload %zu bytes\n", stock_bytes.size(),
              (unsigned long long)Fnv(stock_bytes), payload.size());

  // What the stock slot-00 leaves are (decides how strict VerifyRepacked's decode check may be).
  io::Pac stock;
  std::string err;
  if (!ii::ParsePac(stock_bytes, stock, err)) { std::fprintf(stderr, "stock does not parse: %s\n", err.c_str()); return 1; }
  const io::Dir* sdb = stock.FindDir("SDB ");
  size_t z_tables = 0, z_nontable = 0, z_undecodable = 0, other = 0;
  for (const io::Entry& e : sdb->ents) {
    if (io::Trim(e.name).size() != 4 || io::Trim(e.name)[2] != '0' || io::Trim(e.name)[3] != '0') continue;
    std::vector<io::Leaf> leaves;
    if (!io::ReadPach(io::Blob(*sdb, e), leaves)) continue;
    for (const auto& leaf : leaves) {
      if (leaf.raw.size() < 16 || std::memcmp(leaf.raw.data(), "ZLIB", 4) != 0) { ++other; continue; }
      const io::Bytes dec = io::Decode(leaf.raw);
      uint32_t count = 0;
      if (dec.empty()) ++z_undecodable;
      else if (ii::IsTable(dec, count)) ++z_tables;
      else ++z_nontable;
    }
  }
  std::printf("stock slot-00 leaves: %zu tables, %zu non-table ZLIB, %zu undecodable ZLIB, %zu other\n",
              z_tables, z_nontable, z_undecodable, other);

  const auto o = ii::Ensure(game, payload, true);
  std::printf("Ensure(want=true): ready=%d note=[%s]\n", (int)o.ready, o.note.c_str());
  std::printf("Check state: %d (0 no folder, 1 no pac, 2 not installed, 3 installed)\n", (int)ii::Check(game));
  const std::vector<uint8_t> repacked = ReadAll(pac);
  const std::vector<uint8_t> backup = ReadAll(game / "pac" / "string.pac.stock");
  std::printf("repacked %zu bytes, backup %zu bytes (stock identical: %s)\n", repacked.size(), backup.size(),
              backup == stock_bytes ? "yes" : "NO");

  io::Pac out;
  if (!ii::ParsePac(repacked, out, err)) { std::fprintf(stderr, "repacked does not parse: %s\n", err.c_str()); return 1; }
  const io::Dir* osdb = out.FindDir("SDB ");
  size_t strings = 0, tables = 0, bad = 0;
  for (const int g : ii::kGroups) {
    char name[8];
    std::snprintf(name, sizeof(name), "%02d09", g);
    CountGroup(*osdb, name, strings, tables, bad);
  }
  std::printf("repacked slot-09: %zu tables, %zu strings, %zu bad leaves\n", tables, strings, bad);
  std::printf("HasSlot09: %s\n", ii::HasSlot09(out) ? "yes" : "no");

  // Idempotency: a second PLAY must cost nothing.
  const auto o2 = ii::Ensure(game, payload, true);
  std::printf("Ensure again: ready=%d note=[%s]\n", (int)o2.ready, o2.note.c_str());
  if (argc > 4 && std::string(argv[4]) == "keep") {
    std::printf("keep: leaving the repacked file in place for inspection\n");
    return (o.ready && strings > 10000 && bad == 0) ? 0 : 1;
  }

  // Restore: switching away must put the stock file back byte-identical.
  static const std::vector<uint8_t> kNoPayload;
  const auto o3 = ii::Ensure(game, kNoPayload, false);
  const std::vector<uint8_t> restored = ReadAll(pac);
  std::printf("Ensure(want=false): ready=%d note=[%s], restored identical: %s, backup left: %s\n",
              (int)o3.ready, o3.note.c_str(), restored == stock_bytes ? "yes" : "NO",
              fs::exists(game / "pac" / "string.pac.stock") ? "yes" : "no");
  return (o.ready && strings > 10000 && bad == 0 && restored == stock_bytes) ? 0 : 1;
}
