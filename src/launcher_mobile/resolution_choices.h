// Copyright (c) 2026 UnknuwProjects
// SPDX-License-Identifier: GPL-3.0-or-later
// The resolution choices Android actually offers, in one place.
//
// The phone launcher and the in-game panel offer five rows (360P to 1080P).
// The game's own GRAPHICS menu shares its table with the PC build, where
// 1440P and 4K are real choices, so on Android it must offer only these
// five: a 1440P or 4K pick there wrote resolution 1 / 2 with draw_height 0
// into launcher_settings.json, which neither the launcher nor the panel
// lists, and both read it back as the 720P default without a word.
//
// Pure (no includes beyond the standard library) so a host test can pin it:
//   tools/tests/android_resolutions_test.cpp
//
// A stored pair that is not one of the five (an old 1440P / 4K pick, a PC
// launcher height such as 576P, a hand edit) reads as the nearest choice
// by picture height, never as a silent default: 1440P and 4K both land on
// 1080P, the highest row Android offers. Callers say so in their log when
// AndroidResolutionIndex reports the pair was mapped. The render-scale
// slider is a separate override (50% to 400%) and is not a row here.
#pragma once

#include <algorithm>
#include <cstdlib>

namespace mlauncher {

// One row: the name shown, the stored pair (`resolution` is the size the
// copies are made at, 0 = 720p and 1 = 1440p; `draw_height` is what the
// renderer draws at, 0 = that whole size), and the picture height the row
// stands for (720P stores draw_height 0 but stands for 720 lines).
struct ResolutionChoice {
  const char* name;
  int resolution, draw_height;
  int height;
};
inline constexpr ResolutionChoice kAndroidResolutions[] = {
    {"360P", 0, 360, 360}, {"480P", 0, 480, 480}, {"540P", 0, 540, 540}, {"720P", 0, 0, 720}, {"1080P", 1, 1080, 1080}};
inline constexpr int kAndroidResolutionCount = int(std::size(kAndroidResolutions));
inline constexpr int kAndroidDefaultResolution = 3;  // 720P, the Android default

inline bool AndroidResolutionSupported(int resolution, int draw_height) {
  for (const ResolutionChoice& c : kAndroidResolutions)
    if (c.resolution == resolution && c.draw_height == draw_height) return true;
  return false;
}

// The row a stored pair reads as: itself when it is one of the five, else
// the nearest by picture height (a tie keeps the lower row). `mapped`, when
// given, says the pair was not a choice of its own, so the caller can log
// the change instead of letting it pass silently.
inline int AndroidResolutionIndex(int resolution, int draw_height, bool* mapped = nullptr) {
  for (int i = 0; i < kAndroidResolutionCount; ++i) {
    if (kAndroidResolutions[i].resolution == resolution && kAndroidResolutions[i].draw_height == draw_height) {
      if (mapped) *mapped = false;
      return i;
    }
  }
  if (mapped) *mapped = true;
  // The height the pair asks for: the draw height when it has one, else the
  // whole size (720p, 1440p, 4K; anything past 4K reads as 4K).
  const int height = draw_height > 0 ? draw_height : resolution <= 0 ? 720 : resolution == 1 ? 1440 : 2160;
  int best = kAndroidDefaultResolution;
  for (int i = 0; i < kAndroidResolutionCount; ++i)
    if (std::abs(kAndroidResolutions[i].height - height) < std::abs(kAndroidResolutions[best].height - height)) best = i;
  return best;
}

}  // namespace mlauncher
