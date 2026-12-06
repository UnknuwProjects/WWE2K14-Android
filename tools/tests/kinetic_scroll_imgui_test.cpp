// S112 SCROLLFEEL review: host test of the Dear ImGui glue (src\kinetic_scroll_imgui.h kinetic::FingerScroll) on a real ImGui context,
// fed touch events the way the SDL3 backend feeds them (AddMouseSourceEvent TouchScreen, then the position / button). No window, no GPU.
//   pwsh -NoProfile -File tools\tests\kinetic_scroll_test.ps1   (builds and runs this after the maths unit)
// Two windows call FingerScroll with one WindowScroll after their widgets, as the importer's columns and the viewer's panels do.
// Cases: a flick flings on after the lift; a drag that starts on a selectable scrolls (hover allowed while an item is active) and does
// not press it (ClearActiveID: the ATTIRES panel's cell would re-import its pac); a touch that catches a fling is not a tap and stops it;
// a tap after the fling has ended is a tap; a fling whose window stops being drawn ends (Moving() false: the launcher's Busy) and
// leaves the other window free to take its own drag.
#include <cmath>
#include <cstdio>
#include <string>

#include "imgui.h"
#include "kinetic_scroll_imgui.h"

namespace {

int g_fail = 0, g_pass = 0;
void Expect(bool ok, const char* what) {
  if (ok) ++g_pass;
  else ++g_fail, std::printf("FAIL: %s\n", what);
}

constexpr float kDt = 1.0f / 120;
constexpr int kItems = 200;

struct Rig {
  kinetic::WindowScroll ws;
  bool draw_a = true, draw_b = true;
  bool scroll_first = false;  // FingerScroll before the widgets, the phone launcher's order (its page child)
  float scroll_a = 0, scroll_b = 0;
  int pressed_a = -1, pressed_b = -1;
  Rig() {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(800, 600);
#if IMGUI_VERSION_NUM >= 19200
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;  // (ImGui 1.92: the atlas grows on demand; nothing uploads it here)
#else
    { unsigned char* px = nullptr; int w = 0, h = 0; io.Fonts->GetTexDataAsRGBA32(&px, &w, &h); }  // (ImGui 1.91: build the atlas before NewFrame)
#endif
  }
  ~Rig() { ImGui::DestroyContext(); }
  void List(const char* name, float x, float& scroll, int& pressed) {
    ImGui::SetNextWindowPos(ImVec2(x, 0));
    ImGui::SetNextWindowSize(ImVec2(200, 400));
    ImGui::Begin(name, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    if (scroll_first) kinetic::FingerScroll(ws, 1.0f, true);
    for (int i = 0; i < kItems; ++i) {
      ImGui::PushID(i);
      if (ImGui::Selectable("item", false, 0, ImVec2(0, 30))) pressed = i;
      ImGui::PopID();
    }
    if (!scroll_first) kinetic::FingerScroll(ws, 1.0f, true);  // after the widgets, as ui_importer.cpp / ui.cpp call it
    scroll = ImGui::GetScrollY();
    ImGui::End();
  }
  void Frame(int n = 1) {
    for (int i = 0; i < n; ++i) {
      ImGui::GetIO().DeltaTime = kDt;
      ImGui::NewFrame();
      if (draw_a) List("A", 0, scroll_a, pressed_a);
      if (draw_b) List("B", 400, scroll_b, pressed_b);
      ImGui::Render();
    }
  }
  static void Src() { ImGui::GetIO().AddMouseSourceEvent(ImGuiMouseSource_TouchScreen); }
  void Down(float x, float y) {
    Src(), ImGui::GetIO().AddMousePosEvent(x, y);
    Src(), ImGui::GetIO().AddMouseButtonEvent(0, true);
    Frame(2);  // (ImGui trickles a touch: the position one frame, the button the next)
  }
  void MoveTo(float x, float y) { Src(), ImGui::GetIO().AddMousePosEvent(x, y), Frame(); }
  void Up() { Src(), ImGui::GetIO().AddMouseButtonEvent(0, false), Frame(); }
  // A flick: down at (x, y0), up by `step` px a frame for `frames` frames, then lift.
  void Flick(float x, float y0, float step, int frames) {
    Down(x, y0);
    for (int i = 1; i <= frames; ++i) MoveTo(x, y0 - step * float(i));
    Up();
  }
};

// The phone launcher's page with two scrollable children inside it (the update-notes box and the log viewer, mobile_main.cpp):
// the page calls FingerScroll before its content with hover_child_windows=false and may_start false while a child is being
// dragged; each child calls it inside, with may_start false while the page or the other child is dragging.
struct NestedRig {
  kinetic::WindowScroll page_ws, c1_ws, c2_ws;
  float page_scroll = 0, c1_scroll = 0, c2_scroll = 0;
  int c1_pressed = -1, c2_pressed = -1;
  ImVec2 c1_min{}, c1_max{}, c2_min{}, c2_max{};
  NestedRig() {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(800, 600);
#if IMGUI_VERSION_NUM >= 19200
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
#else
    { unsigned char* px = nullptr; int w = 0, h = 0; io.Fonts->GetTexDataAsRGBA32(&px, &w, &h); }  // (ImGui 1.91: build the atlas before NewFrame)
#endif
  }
  ~NestedRig() { ImGui::DestroyContext(); }
  void Child(const char* name, float h, kinetic::WindowScroll& ws, const kinetic::WindowScroll& other, float& scroll, int& pressed,
             ImVec2& mn, ImVec2& mx) {
    ImGui::BeginChild(name, ImVec2(0, h), ImGuiChildFlags_Border);
    mn = ImGui::GetWindowPos();
    mx = ImVec2(mn.x + ImGui::GetWindowSize().x, mn.y + ImGui::GetWindowSize().y);
    kinetic::FingerScroll(ws, 1.0f, false, !page_ws.dragging && !other.dragging);
    for (int i = 0; i < 200; ++i) {
      ImGui::PushID(i);
      if (ImGui::Selectable("citem", false, 0, ImVec2(0, 30))) pressed = i;
      ImGui::PopID();
    }
    scroll = ImGui::GetScrollY();
    ImGui::EndChild();
  }
  void Frame(int n = 1) {
    for (int i = 0; i < n; ++i) {
      ImGui::GetIO().DeltaTime = kDt;
      ImGui::NewFrame();
      ImGui::SetNextWindowPos(ImVec2(0, 0));
      ImGui::SetNextWindowSize(ImVec2(400, 600));
      ImGui::Begin("P", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
      kinetic::FingerScroll(page_ws, 1.0f, false, !c1_ws.dragging && !c2_ws.dragging, false);
      for (int i = 0; i < 3; ++i) ImGui::Text("page item %d", i);
      Child("C1", 200, c1_ws, c2_ws, c1_scroll, c1_pressed, c1_min, c1_max);
      for (int i = 0; i < 3; ++i) ImGui::Text("page middle %d", i);
      Child("C2", 150, c2_ws, c1_ws, c2_scroll, c2_pressed, c2_min, c2_max);
      for (int i = 0; i < 40; ++i) ImGui::Text("page below %d", i);
      page_scroll = ImGui::GetScrollY();
      ImGui::End();
      ImGui::Render();
    }
  }
  static void Src() { ImGui::GetIO().AddMouseSourceEvent(ImGuiMouseSource_TouchScreen); }
  void Down(float x, float y) {
    Src(), ImGui::GetIO().AddMousePosEvent(x, y);
    Src(), ImGui::GetIO().AddMouseButtonEvent(0, true);
    Frame(2);
  }
  void MoveTo(float x, float y) { Src(), ImGui::GetIO().AddMousePosEvent(x, y), Frame(); }
  void Up() { Src(), ImGui::GetIO().AddMouseButtonEvent(0, false), Frame(); }
  void Flick(float x, float y0, float step, int frames) {
    Down(x, y0);
    for (int i = 1; i <= frames; ++i) MoveTo(x, y0 - step * float(i));
    Up();
  }
  ImVec2 Center(ImVec2 mn, ImVec2 mx) const { return ImVec2((mn.x + mx.x) / 2, (mn.y + mx.y) / 2); }
  void Drag(float x, float y0, float step, int frames) {
    Down(x, y0);
    for (int i = 1; i <= frames; ++i) MoveTo(x, y0 - step * float(i));
    Up();
  }
};

}  // namespace

int main() {
  {  // A flick flings on after the lift (the report).
    Rig r;
    r.Flick(100, 350, 25, 8);  // 3000 px/s upward
    const float at_lift = r.scroll_a;
    r.Frame(10);
    Expect(at_lift > 100, "the drag scrolled the list it started in");
    Expect(r.scroll_a > at_lift + 50 && r.ws.Moving(), "the list moves on after the finger lifts");
    Expect(r.scroll_b == 0, "the other window did not move");
  }
  {  // ATTUI: a drag that starts on a selectable scrolls (hover allowed while it is active) and does not press it.
    Rig r;
    r.Down(100, 300);
    for (int i = 1; i <= 30; ++i) r.MoveTo(100, 300 - 2.0f * float(i));  // a slow drag: 240 px/s, no fling
    r.Up();
    r.Frame(3);
    Expect(r.scroll_a > 40, "a drag begun on a selectable scrolls its window");
    Expect(r.pressed_a < 0, "the selectable the drag began on is not pressed");
  }
  {  // A touch that catches a fling is not a tap, and stops it; a tap after the fling has ended is a tap.
    Rig r;
    r.Flick(100, 350, 25, 8);
    r.Frame(6);
    Expect(r.ws.Moving(), "(the fling runs)");
    r.Down(100, 200);
    const float caught_at = r.scroll_a;
    r.Up();
    r.Frame(10);
    Expect(r.pressed_a < 0, "the touch that caught the fling is not a tap");
    Expect(!r.ws.Moving() && std::fabs(r.scroll_a - caught_at) < 1, "the catching touch stopped the fling where it was");
    r.Down(100, 200);
    r.Up();
    r.Frame(2);
    Expect(r.pressed_a >= 0, "a tap once the fling has stopped is a tap");
  }
  {
    Rig q;  // the same after a fling that ran out by itself
    q.Flick(100, 350, 4, 8);
    q.Frame(600);
    Expect(!q.ws.Moving(), "(a fling runs out)");
    q.Down(100, 200);
    q.Up();
    q.Frame(2);
    Expect(q.pressed_a >= 0, "a tap after a fling ran out is a tap");
  }
  {  // The launcher's order (FingerScroll before the widgets): a drag does not press, a catching touch is not a tap, a later tap is.
    Rig r;
    r.scroll_first = true;
    r.Down(100, 300);
    for (int i = 1; i <= 30; ++i) r.MoveTo(100, 300 - 2.0f * float(i));
    r.Up();
    r.Frame(3);
    Expect(r.scroll_a > 40 && r.pressed_a < 0, "launcher order: a drag scrolls and presses nothing");
    r.Flick(100, 350, 25, 8);
    r.Frame(6);
    Expect(r.ws.Moving(), "(launcher order: the fling runs)");
    r.Down(100, 200);
    r.Up();
    r.Frame(4);
    Expect(r.pressed_a < 0 && !r.ws.Moving(), "launcher order: the touch that caught the fling is not a tap");
    r.Down(100, 200);
    r.Up();
    r.Frame(2);
    Expect(r.pressed_a >= 0, "launcher order: a tap once the fling has stopped is a tap");
  }
  {  // A fling whose window stops being drawn ends; the other window can then take its own drag.
    Rig r;
    r.Flick(100, 350, 25, 8);
    r.Frame(2);
    Expect(r.ws.Moving(), "(the fling runs)");
    r.draw_a = false;  // the window closes mid-fling (a combo popup, the launcher's page left for HOME)
    r.Frame(2);
    Expect(!r.ws.Moving(), "a fling whose window is no longer drawn stops (the launcher sleeps again)");
    r.Down(500, 350);
    for (int i = 1; i <= 10; ++i) r.MoveTo(500, 350 - 10.0f * float(i));
    r.Up();
    Expect(r.scroll_b > 50, "the other window takes a drag after the flung window closed");
  }
  {  // A drag that starts inside a child scrolls the child, not the page or the other child.
    NestedRig r;
    r.Frame(2);
    const ImVec2 c = r.Center(r.c1_min, r.c1_max);
    r.Drag(c.x, c.y, 2, 30);  // a slow drag: 60 px up, no fling
    r.Frame(3);
    Expect(r.c1_scroll > 40, "nested: a drag inside the child scrolls the child");
    Expect(r.page_scroll == 0, "nested: the page does not move for a drag inside the child");
    Expect(r.c2_scroll == 0, "nested: the other child does not move for a drag inside the child");
    Expect(r.c1_pressed < 0, "nested: the drag presses nothing in the child");
  }
  {  // The same for the second child.
    NestedRig r;
    r.Frame(2);
    const ImVec2 c = r.Center(r.c2_min, r.c2_max);
    r.Drag(c.x, c.y, 2, 30);
    r.Frame(3);
    Expect(r.c2_scroll > 40, "nested: a drag inside the second child scrolls it");
    Expect(r.page_scroll == 0 && r.c1_scroll == 0, "nested: neither the page nor the first child moves");
    Expect(r.c2_pressed < 0, "nested: the drag presses nothing in the second child");
  }
  {  // A drag in the page (the gap between the children) scrolls the page, not the children.
    NestedRig r;
    r.Frame(2);
    const ImVec2 c = r.Center(r.c1_min, r.c1_max);
    r.Drag(c.x, (r.c1_max.y + r.c2_min.y) / 2, 2, 30);
    r.Frame(3);
    Expect(r.page_scroll > 40, "nested: a drag in the page scrolls the page");
    Expect(r.c1_scroll == 0 && r.c2_scroll == 0, "nested: neither child moves for a drag in the page");
  }
  {  // A drag that starts in a child and wanders out of it keeps scrolling the child, not the page.
    NestedRig r;
    r.Frame(2);
    const ImVec2 c = r.Center(r.c1_min, r.c1_max);
    r.Drag(c.x, c.y, 2, 80);  // 160 px up: out of the child's top edge, still on screen
    r.Frame(3);
    Expect(r.c1_scroll > 100, "nested: a drag that leaves the child keeps scrolling it");
    Expect(r.page_scroll == 0 && r.c2_scroll == 0, "nested: the page and the other child stay put");
  }
  {  // A drag that starts in the page and wanders over a child keeps scrolling the page.
    NestedRig r;
    r.Frame(2);
    const ImVec2 c = r.Center(r.c2_min, r.c2_max);
    r.Drag(c.x, r.c2_max.y + 15, 2, 100);  // 200 px up: from below the second child, over it
    r.Frame(3);
    Expect(r.page_scroll > 40, "nested: a drag that wanders over a child keeps scrolling the page");
    Expect(r.c1_scroll == 0 && r.c2_scroll == 0, "nested: neither child claims a drag the page started");
  }
  {  // A drag that starts in a child, scrolls it, then drags back down over the other child: the child scrolls back, the other
    // child and the page never claim it.
    NestedRig r;
    r.Frame(2);
    const ImVec2 c = r.Center(r.c1_min, r.c1_max);
    r.Drag(c.x, c.y, 2, 30);
    r.Frame(3);
    Expect(r.c1_scroll > 40, "(nested: the child scrolled first)");
    r.Drag(c.x, c.y, -2, 100);  // 200 px down: over the second child
    r.Frame(3);
    Expect(r.c1_scroll == 0, "nested: the child scrolls back down");
    Expect(r.page_scroll == 0 && r.c2_scroll == 0, "nested: the page and the other child never claim the drag");
  }
  {  // A flick in a child flings the child, not the page or the other child.
    NestedRig r;
    r.Frame(2);
    const ImVec2 c = r.Center(r.c2_min, r.c2_max);
    r.Flick(c.x, c.y, 25, 8);  // 3000 px/s upward
    const float at_lift = r.c2_scroll;
    r.Frame(10);
    Expect(at_lift > 100, "nested: the flick scrolled the child it started in");
    Expect(r.c2_scroll > at_lift + 50 && r.c2_ws.Moving(), "nested: the child flings on after the lift");
    Expect(r.page_scroll == 0 && r.c1_scroll == 0, "nested: the page and the other child do not move");
  }
  {  // A touch that catches a child's fling is not a tap, and stops it; a tap after the fling has stopped is a tap.
    NestedRig r;
    r.Frame(2);
    const ImVec2 c = r.Center(r.c2_min, r.c2_max);
    r.Flick(c.x, c.y, 25, 8);
    r.Frame(6);
    Expect(r.c2_ws.Moving(), "(nested: the fling runs)");
    r.Down(c.x, c.y);
    const float caught_at = r.c2_scroll;
    r.Up();
    r.Frame(10);
    Expect(r.c2_pressed < 0, "nested: the touch that caught the child's fling is not a tap");
    Expect(!r.c2_ws.Moving() && std::fabs(r.c2_scroll - caught_at) < 1, "nested: the catching touch stopped the child's fling");
    r.Down(c.x, c.y);
    r.Up();
    r.Frame(2);
    Expect(r.c2_pressed >= 0, "nested: a tap once the child's fling has stopped is a tap");
  }
  {  // A touch inside a child stops the page's fling (the page's hover leaves child windows out, so it does not catch it).
    NestedRig r;
    r.Frame(2);
    const ImVec2 p = r.Center(r.c2_min, r.c2_max);
    r.Flick(p.x, r.c2_max.y + 100, 15, 8);  // a flick in the page, well below the second child: 1800 px/s upward
    r.Frame(6);
    Expect(r.page_ws.Moving(), "(nested: the page's fling runs)");
    const ImVec2 c = r.Center(r.c2_min, r.c2_max);  // the child's current place (the page scrolled under it)
    r.Down(c.x, c.y);
    const float page_at = r.page_scroll;  // the touch-down stopped the fling
    r.Up();
    r.Frame(10);
    Expect(!r.page_ws.Moving() && std::fabs(r.page_scroll - page_at) < 1, "nested: a touch inside a child stops the page's fling");
  }
  std::printf("kinetic_scroll_imgui_test: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
