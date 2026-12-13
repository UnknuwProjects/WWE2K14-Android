// S103 SPBF (review M1): the one decision "is this crowd figure drawn" of the stream-free crowd (live_crowd.cpp add_member), pure, so a unit test (tools\crowd\crowd_density_test.cpp) can prove that CROWD DENSITY
// applies to the far CARDS as well as the members (the stream binder culls both: binder.h CrowdRank, crowd_cards_core.cpp). The first stream-free version returned from the card branch before the density test.
// No game or SDK includes.
#pragma once

#include <algorithm>
#include <atomic>

namespace rdr_scene::crowd_density {

enum class Figure { Skipped, Culled, Drawn };   // Skipped: a test switch left this kind out (counted as a skip); Culled: the player's CROWD DENSITY (counted, not a skip); Drawn

// The in-game panel can change the density while a match is running. PlayerQuality keeps the value the
// run started with (start_settings.h: written once, before reader threads exist), so the live value has
// its own atomic. ApplyStartSettings seeds it from the start flag; the panel writes it; LiveCrowd reads
// it once per recorded frame, so one frame never mixes two densities. -1 means no start or panel value
// yet (the offline rigs), and the caller's start value is used instead.
inline std::atomic<int> g_live_density{-1};
inline void SetLiveDensity(int density) {
  g_live_density.store(std::clamp(density, 0, 100), std::memory_order_relaxed);
}
inline int LiveDensity(int start_density) {
  const int live = g_live_density.load(std::memory_order_relaxed);
  return live >= 0 ? live : std::clamp(start_density, 0, 100);
}

// Signs and foam hands belong to the crowd too. They keep their old behaviour at every density above
// zero; at zero the arena is empty, so they are left out with the people who would hold them.
inline bool PropsDrawn(int density) { return density > 0; }

// `rank()` is the figure's 0-99 density rank (crowd_rank.h); it is asked only when density < 100 (100 = every figure: no test, no cost) and only for a figure not already skipped.
template <class RankFn>
inline Figure Decide(bool card, bool no_cards, bool no_members, int density, RankFn rank) {
  if (card ? no_cards : no_members) return Figure::Skipped;
  if (density < 100 && int(rank()) >= density) return Figure::Culled;
  return Figure::Drawn;
}

}  // namespace rdr_scene::crowd_density
