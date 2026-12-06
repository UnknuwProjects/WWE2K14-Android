// v0.6.6 (panel live toggles): MENU TOUCH applies at the panel close, no restart. The open captures the
// switch and forces it off, the toggle writes the remembered value, the close restores the picked one.
// This drives the REAL src/touch_state.h through the same three steps the panel takes (ingame_panel.h
// OnOpened / the MENU TOUCH toggle's ApplyMenuTouchLive / OnClosed); the panel wiring itself is two lines
// calling those same steps, checked by review (the panel header needs ImGui and the game, so it cannot
// compile here). It proves the remembered-value contract, not the panel's widgets.
//
//   g++ -std=c++20 -Wall -Wextra -I src tools/tests/panel_live_toggles_test.cpp -o /tmp/panel_live_toggles_test
//   /tmp/panel_live_toggles_test
#include <cstdio>

#include "touch_state.h"

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, what)                                                     \
  do {                                                                        \
    if (!(cond)) {                                                            \
      std::printf("FAIL: %s\n", what);                                       \
      ++g_fail;                                                               \
    } else {                                                                  \
      std::printf("PASS: %s\n", what);                                       \
      ++g_pass;                                                               \
    }                                                                         \
  } while (0)

namespace touch_state = wwe2k14::touch_state;

// The panel's three steps, in the order it takes them (ingame_panel.h): the open captures the switch and
// forces it off so touches reach the panel; the toggle writes the remembered value; the close restores it.
static bool OpenRemembered() {
  const bool remembered = touch_state::Enabled();
  touch_state::SetEnabled(false);
  return remembered;
}
static void ToggleRemembered(bool& remembered, bool on) { remembered = on; }  // ApplyMenuTouchLive's half
static void CloseRestore(bool remembered) { touch_state::SetEnabled(remembered); }  // OnClosed's half

int main() {
  // 1. On at the open, toggled off: the close leaves it off, no restart.
  {
    touch_state::SetEnabled(true);
    bool remembered = OpenRemembered();
    CHECK(!touch_state::Enabled(), "open: the switch is forced off while the panel is open");
    ToggleRemembered(remembered, false);
    CHECK(!touch_state::Enabled(), "toggle off: nothing flips while the panel is open");
    CloseRestore(remembered);
    CHECK(!touch_state::Enabled(), "close: menu touch stays off after toggling it off");
    CHECK(!touch_state::MenuTouchLive(), "close: menu touch is not live with the switch off");
  }
  // 2. Off at the open, toggled on: the close leaves it on.
  {
    touch_state::SetEnabled(false);
    bool remembered = OpenRemembered();
    ToggleRemembered(remembered, true);
    CloseRestore(remembered);
    CHECK(touch_state::Enabled(), "close: menu touch is on after toggling it on");
    CHECK(touch_state::MenuTouchLive(), "close: menu touch is live with the switch on");
  }
  // 3. Untouched: the close gives back exactly what the open found.
  {
    touch_state::SetEnabled(true);
    const bool remembered = OpenRemembered();
    CloseRestore(remembered);
    CHECK(touch_state::Enabled(), "close: untouched, the open-time value comes back");
  }
  // 4. Toggled twice: the close restores the last pick, not the first.
  {
    touch_state::SetEnabled(true);
    bool remembered = OpenRemembered();
    ToggleRemembered(remembered, false);
    ToggleRemembered(remembered, true);
    CloseRestore(remembered);
    CHECK(touch_state::Enabled(), "close: toggled off then on, the last pick wins");
  }
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
