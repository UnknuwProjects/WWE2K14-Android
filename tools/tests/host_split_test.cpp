// Copyright (c) 2026 UnknuwProjects
// SPDX-License-Identifier: GPL-3.0-or-later
// S177 MATCHSPLIT: the scene host frame split's pure rules
// (src/renderer_host/host_split.h) - the rung a device gets, the CPU list
// count, the per-frame Decide reasons (panel/HUD overlay textures are the
// late path in scene_host.cpp, not a Decide input), the census window, and
// the frame hash the order proof reads. 0 game runs.
//   pwsh -NoProfile -File tools\tests\host_split_test.ps1
#include <cstdio>
#include <cstring>
#include <string>

#include "renderer_host/host_split.h"

using namespace wwe2k14::scene_host::host_split;

static int g_fail = 0, g_pass = 0;
static void Check(bool ok, const char* what) {
  if (ok) ++g_pass;
  else ++g_fail, std::printf("FAIL %s\n", what);
}

static Inputs Split() {
  Inputs in;
  in.on = true;
  in.rung = 1;
  return in;
}

int main() {
  // The rung: 4 or more cores, whatever the clusters; fewer stays on the
  // one-thread frame. The user phone (6 slow + 2 fast) and a 2+6 phone
  // whose six "slow" cores are big ones both get it.
  Check(Rung(Cores{8, 2, true}) == 1, "8 cores 6+2: rung 1");
  Check(Rung(Cores{8, 6, true}) == 1, "8 cores 2+6: rung 1");
  Check(Rung(Cores{4, 4, false}) == 1, "4 alike cores: rung 1");
  Check(Rung(Cores{6, 2, true}) == 1, "6 cores: rung 1");
  Check(Rung(Cores{3, 3, false}) == 0, "3 cores: rung 0");
  Check(Rung(Cores{2, 1, true}) == 0, "2 cores: rung 0");
  Check(Rung(Cores{0, 0, false}) == 0, "unknown cores: rung 0");

  // The CPU list count: the cores the device has, parked ones included;
  // a damaged list is no count at all (the caller keeps its floor).
  Check(CountCpuList("0-7") == 8, "\"0-7\" is 8");
  Check(CountCpuList("0-3,4-7") == 8, "\"0-3,4-7\" is 8");
  Check(CountCpuList("0-3,6") == 5, "\"0-3,6\" is 5");
  Check(CountCpuList("0\n") == 1, "\"0\" with the sysfs newline is 1");
  Check(CountCpuList("") == 0, "empty is no count");
  Check(CountCpuList(nullptr) == 0, "null is no count");
  Check(CountCpuList("7-0") == 0, "a backwards range is no count");
  Check(CountCpuList("0-") == 0, "an open range is no count");
  Check(CountCpuList("0-x") == 0, "a damaged range is no count");
  Check(CountCpuList("0-7x") == 0, "trailing junk is no count");

  // Decide: the plain match frame splits; each reason alone keeps the
  // frame on rdr_host, and the switch / rung outrank the rest so a window
  // with the split off never blames the tween.
  Check(Decide(Split()) == kSplit, "a plain frame splits");
  { Inputs in = Split(); in.on = false; Check(Decide(in) == kOff, "switch off"); }
  { Inputs in = Split(); in.rung = 0; Check(Decide(in) == kNoRung, "no rung"); }
  { Inputs in = Split(); in.tween = true; Check(Decide(in) == kTween, "decoupled 120 tween"); }
  { Inputs in = Split(); in.precompile = true; Check(Decide(in) == kPrecompile, "precompile boot"); }
  { Inputs in = Split(); in.shots = true; Check(Decide(in) == kShots, "read-backs active"); }
  { Inputs in = Split(); in.portrait = true; Check(Decide(in) == kPortrait, "portrait pending"); }
  { Inputs in = Split(); in.held_start = true; Check(Decide(in) == kHeldStart, "held scene start"); }
  { Inputs in = Split(); in.on = false; in.tween = true; Check(Decide(in) == kOff, "off outranks tween"); }
  { Inputs in = Split(); in.rung = 0; in.shots = true; Check(Decide(in) == kNoRung, "no rung outranks read-backs"); }
  { Inputs in = Split(); in.tween = true; in.shots = true; Check(Decide(in) == kTween, "tween outranks read-backs"); }

  // Every reason has a census name, and the split itself is not one.
  for (int w = 0; w < kWhyCount; ++w) Check(WhyName(w)[0] != '\0' && std::strcmp(WhyName(w), "split") != 0, "each reason is named");
  Check(std::strcmp(WhyName(kSplit), "split") == 0, "kSplit names itself");

  // The rung line says the device, the cores and the switch, both ways.
  const std::string up = RungLine(Cores{8, 2, true}, 1);
  Check(up.find("[host][split] rung 1 of 1") == 0 && up.find("8 cores") != std::string::npos &&
            up.find("wwe2k14_rdr_host_split") != std::string::npos,
        "rung 1 line names the switch");
  const std::string down = RungLine(Cores{2, 2, false}, 0);
  Check(down.find("rung 0") != std::string::npos && down.find("fewer than 4 cores") != std::string::npos,
        "rung 0 line names the reason");

  // The census window: split and per-reason counts since the last line,
  // then the window resets (the 600-frame line in scene_host.cpp).
  Census c;
  for (int i = 0; i < 590; ++i) c.Note(kSplit);
  for (int i = 0; i < 7; ++i) c.Note(kLate);
  for (int i = 0; i < 3; ++i) c.Note(kShots);
  const std::string w1 = c.Line();
  Check(w1.find("record stage 590") != std::string::npos && w1.find("on rdr_host 10") != std::string::npos &&
            w1.find("read-backs 3") != std::string::npos && w1.find("late") != std::string::npos,
        "window counts split and reasons");
  c.Note(kSplit);
  const std::string w2 = c.Line();
  Check(w2.find("record stage 1, on rdr_host 0") != std::string::npos, "the window resets after its line");
  Check(Census{}.Line().find("record stage 0, on rdr_host 0") != std::string::npos, "an empty window still prints");

  // The frame hash: the same frame hashes the same wherever it lives; a
  // changed tick, span or present flag changes it. The upload seal (set at
  // the hand-over) does not, or 'H' and 'R' could never agree.
  rdr::Frame a, b;
  a.tick = b.tick = 42;
  Check(FrameHash(a) == FrameHash(b), "the same frame hashes the same");
  b.upload_seal = 7;
  Check(FrameHash(a) == FrameHash(b), "the upload seal is not hashed");
  b.tick = 43;
  Check(FrameHash(a) != FrameHash(b), "a new tick hashes apart");
  b.tick = 42, b.present_fill = true;
  Check(FrameHash(a) != FrameHash(b), "menu stretch (present_fill) hashes apart");
  static const rdr::PresentOp present{};
  b.present_fill = false, b.presents = {&present, 1};
  Check(FrameHash(a) != FrameHash(b), "a present span hashes apart");

  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
