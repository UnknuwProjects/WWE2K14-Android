// Host check for the payload-direct Indonesian hook (src/indonesian_payload.h + src/indonesian_strings.h Load).
// Loads the shipped payload (assets/launcher/indonesian_strings.bin) with the shared parser - the exact code the
// game's loader runs - and answers lookups from it the way the hook will, then checks the answers against the
// translation CSV's first rows (id 0 "Tekan tombol START", 2 "TERIMA", 3 "SISA", 5 "UBAH"). It also proves the
// fallback trigger: a damaged payload file fails the parse, so the loader falls back to the slot-09 tables.
// A full CSV cross-check (all 11,303 ids) is a Python step, not this harness: the CSV has quoted multi-line
// fields, and this file stays std-only. Usage:
//   indonesian_payload_harness <indonesian_strings.bin> [expected-count, default 11303]
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "indonesian_payload.h"

namespace fs = std::filesystem;
namespace ip = wwe2k14::indonesian_payload;

static std::vector<uint8_t> ReadAll(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

static bool Lookup(const ip::Payload& p, uint32_t id, const char* want) {
  const auto it = p.strings.find(id);
  if (it == p.strings.end()) {
    std::printf("lookup id %u: MISS (want [%s])\n", id, want);
    return false;
  }
  const bool ok = it->second == want;
  std::printf("lookup id %u: [%s] %s\n", id, it->second.c_str(), ok ? "ok" : "MISMATCH");
  return ok;
}

int main(int argc, char** argv) {
  if (argc < 2 || argc > 3) {
    std::fprintf(stderr, "usage: %s <indonesian_strings.bin> [expected-count]\n", argv[0]);
    return 2;
  }
  const size_t expected = argc > 2 ? size_t(std::atoll(argv[2])) : 11303;  // Phase 2: 11,303 translated ids
  const std::vector<uint8_t> bytes = ReadAll(argv[1]);
  std::printf("payload %zu bytes\n", bytes.size());
  if (bytes.size() < 16 || std::memcmp(bytes.data(), ip::kPayloadMagic, 8) != 0) {
    std::fprintf(stderr, "not an Indonesian strings file\n");
    return 1;
  }
  const uint32_t raw_count = importer::io::L32(bytes.data() + 12);
  std::printf("raw record count %u, version %u\n", raw_count, importer::io::L32(bytes.data() + 8));

  // The records arrive sorted by id (build_payload.py sorts them): a file that is not sorted is not the shipped one.
  bool sorted = true;
  uint32_t prev = 0;
  for (uint32_t i = 0; i < raw_count; ++i) {
    const uint32_t id = importer::io::L32(bytes.data() + 16 + 12 * size_t(i));
    if (i > 0 && id <= prev) sorted = false;
    prev = id;
  }
  std::printf("records sorted by id: %s\n", sorted ? "yes" : "NO");

  ip::Payload payload;
  std::string err;
  if (!ip::ReadPayload(bytes, payload, err)) {
    std::fprintf(stderr, "ReadPayload failed: %s\n", err.c_str());
    return 1;
  }
  std::printf("parsed %zu strings (raw %u, expected %zu)\n", payload.strings.size(), raw_count, expected);

  // The hook's answers, from the CSV's first rows.
  bool ok = true;
  ok = Lookup(payload, 0, "Tekan tombol START") && ok;
  ok = Lookup(payload, 2, "TERIMA") && ok;
  ok = Lookup(payload, 3, "SISA") && ok;
  ok = Lookup(payload, 5, "UBAH") && ok;
  // An id no translation covers: the hook falls through to the game's English.
  const bool miss = payload.strings.find(999999) == payload.strings.end();
  std::printf("lookup id 999999: %s\n", miss ? "miss (English, as designed)" : "HIT (unexpected)");
  ok = miss && ok;

  // The fallback trigger: a damaged payload must fail the parse, so the loader falls back to slot-09.
  std::vector<uint8_t> cut(bytes.begin(), bytes.begin() + 10);
  ip::Payload junk;
  const bool cut_fails = !ip::ReadPayload(cut, junk, err);
  std::printf("truncated payload rejected: %s\n", cut_fails ? "yes" : "NO");
  ok = cut_fails && ok;
  const bool empty_fails = !ip::ReadPayload({}, junk, err);
  std::printf("empty payload rejected: %s\n", empty_fails ? "yes" : "NO");
  ok = empty_fails && ok;

  const bool pass = ok && sorted && payload.strings.size() == expected && raw_count == expected;
  std::printf("%s\n", pass ? "PASS" : "FAIL");
  return pass ? 0 : 1;
}
