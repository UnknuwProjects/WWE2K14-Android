// Copyright (c) 2026 UnknuwProjects
// SPDX-License-Identifier: GPL-3.0-or-later
// wwe2k14 - the Indonesian translation payload (INDOSTR1), read by both the launcher and the game.
//
// The payload is the translations themselves (assets\launcher\indonesian_strings.bin, built from the
// translation CSV by tools\indonesian\build_payload.py): magic "INDOSTR1", u32 version (1), u32 count,
// then count records (u32 id, u32 offset, u32 length into the blob that follows) and the blob (the texts
// back to back, UTF-8, no terminators). Records are sorted by id. An empty text means "not translated" and
// is left out; the caller falls back to English for that id.
//
// One parser, two readers: the launcher (src\launcher\indonesian_install.h, which used to hold its own copy)
// and the game's GetString hook (src\indonesian_strings.h, which reads the payload file the launcher hands
// it with --wwe2k14_indonesian_strings). Keeping the parse in one place means the host harness
// (tools\indonesian\indonesian_payload_harness.cpp) tests the exact code the game runs. This header is std
// only plus the importer's byte helpers, so both sides can include it.
#pragma once

#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "importer/pack_io.h"

namespace wwe2k14::indonesian_payload {

inline constexpr const char* kPayloadMagic = "INDOSTR1";
inline constexpr uint32_t kPayloadVersion = 1;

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
    if (len == 0) continue;  // an empty text means "not translated": the caller falls back to English
    const std::string text(reinterpret_cast<const char*>(bytes.data()) + blob + off, len);
    if (text.find('\0') != std::string::npos) return error = "a string holds a NUL byte", false;
    if (!out.strings.emplace(id, text).second) return error = "id " + std::to_string(id) + " twice", false;
  }
  return true;
}

}  // namespace wwe2k14::indonesian_payload
