// S116 HEATCLOCK: src\\perf_hint_work.h's reported work on made-up frames (run_dynres_test.ps1 builds it with the same rex shims).
// Checks: a 60 fps frame that waits for the vblank tick reports its work, not the 16.7 ms period; a render-host-bound frame reports the
// host's CPU; a frame with no fence wait reports its length; the result is never 0 or negative; 30 fps frames the same; the switch off
// reports the length (the pre-S116 behaviour). Plus the fence waits TakeWaits() reports (frame_split.h): the wait FenceBegin/FenceEnd
// stamped reads back about that long, and the next take reads ~0 (the prerequisite slice this round ports would otherwise fail silently).
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

#include "../../../src/frame_split.h"
#include "../../../src/perf_hint_work.h"

static int failures = 0;
static void Check(bool ok, const char* what, double got) {
  std::printf("%s %s (got %.3f)\n", ok ? "ok:  " : "FAIL:", what, got);
  if (!ok) ++failures;
}
static bool Near(double a, double b) { return std::fabs(a - b) < 1e-6; }

int main() {
  using wwe2k14::perf_hint_work::WorkMs;
  double v = WorkMs(16.667, 12.0, -1.0, -1.0);
  Check(Near(v, 4.667), "60 fps frame waiting 12 ms for the tick reports 4.667 ms of work", v);
  v = WorkMs(16.667, 12.0, 15.0, -1.0);
  Check(Near(v, 15.0), "render host at 15 ms CPU: the host's CPU is reported", v);
  v = WorkMs(16.667, 12.0, 2.0, 9.0);
  Check(Near(v, 9.0), "record stage at 9 ms CPU: the longest stage is reported", v);
  v = WorkMs(16.667, 0.0, -1.0, -1.0);
  Check(Near(v, 16.667), "no fence wait measured: the frame's length", v);
  v = WorkMs(16.667, -3.0, -1.0, -1.0);
  Check(Near(v, 16.667), "a negative wait counts as none", v);
  v = WorkMs(16.667, 20.0, -1.0, -1.0);
  Check(Near(v, 0.1), "a wait longer than the frame: the 0.1 ms floor (a report must be positive)", v);
  v = WorkMs(33.333, 25.0, 6.0, -1.0);
  Check(Near(v, 8.333), "30 fps frame waiting 25 ms: 8.333 ms", v);
  v = WorkMs(40.0, 1.0, -1.0, -1.0);
  Check(Near(v, 39.0), "a late frame with little wait stays long (the system raises the clocks for it)", v);

  wwe2k14::perf_hint_work::Work work;
  v = work.Take(16.667, 12.0, -1.0);
  Check(Near(v, 4.667), "Work::Take with the switch on (default), host unknown here", v);
  cvar_wwe2k14_android_perf_hint_work = false;
  v = work.Take(16.667, 12.0, -1.0);
  Check(Near(v, 16.667), "Work::Take with --wwe2k14_android_perf_hint_work=false: the frame's length", v);

  // The fence waits TakeWaits() reports are the ones FenceBegin/FenceEnd stamped (frame_split.h): a ~2 ms wait reads back about
  // that long, and the next take reads ~0 (a port of the prerequisite that stamped nothing would report the frame's length).
  wwe2k14::frame_split::FenceBegin();
  std::this_thread::sleep_for(std::chrono::milliseconds(2));
  wwe2k14::frame_split::FenceEnd();
  const double first_take = wwe2k14::frame_split::TakeWaits().fence;
  const double second_take = wwe2k14::frame_split::TakeWaits().fence;
  Check(first_take > 1.0 && first_take < 10.0, "takewaits.fence_reads_the_wait", first_take);
  Check(second_take < 0.5, "takewaits.second_take_empty", second_take);

  std::printf(failures ? "perf_hint_work_test: %d FAILED\n" : "perf_hint_work_test: all passed\n", failures);
  return failures ? 1 : 0;
}
