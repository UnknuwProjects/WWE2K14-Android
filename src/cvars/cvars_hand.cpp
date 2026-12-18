// S110 CVARSHARD: the case ring's five cvars, DEFINED by hand. They used to be defined in src\case\case_hook.h under `#ifdef WWE2K14_CASE_CVARS` (bookmark.h defined the macro: "defined here, once"; the
// standalone builds, case_selftest and the phone's case code, include case_hook.h without the SDK and never saw them). The generator (tools\compile\cvar_shard.py) would have copied that
// macro into a shard, where nothing defines it, so these five are not generated: the shards are always built into the game target, which is the one unit that defined them.
// case_hook.h keeps `#ifdef WWE2K14_CASE_CVARS` for the declarations and ConfigFromCvars (the includer that reads them: bookmark.h).
// Every other cvar of the headers is in src\cvars\cvars_<n>.cpp (generated: do not edit those).
#include <cstdint>
#include <string>

#include <rex/cvar.h>

#include "cvar_defaults.h"   // kCaseMbDefault (192 on phones, 512 elsewhere)

REXCVAR_DEFINE_BOOL(wwe2k14_case, false, "wwe2k14", "Session 101: keep the last seconds in memory for the bug button (case zip). Off by default; on by itself for a +dev PC build with --wwe2k14_rdr_owner");
REXCVAR_DEFINE_BOOL(wwe2k14_case_auto, false, "wwe2k14", "Session 101: an automatic hitch bookmark also writes a case zip (needs the case ring on). Default off");
REXCVAR_DEFINE_DOUBLE(wwe2k14_case_window_s, 5.0, "wwe2k14", "Session 101: seconds of frames the case ring keeps");
REXCVAR_DEFINE_INT32(wwe2k14_case_mb, kCaseMbDefault, "wwe2k14", "Session 101: the case ring's byte cap in MB (phones: 192)");
REXCVAR_DEFINE_STRING(wwe2k14_case_dir, "", "wwe2k14", "Session 101: where case zips go (default: out\\cases in a +dev build, cases\\ beside the exe otherwise; phone: the WWE 2K14 folder cases\\)");

// S110 ENTRWAIT2: declared by src\scene_start_wait_hooks.h; defined here by hand (a landing applies a note's edits and cannot run tools\compile\cvar_shard.py, which would move a header definition).
REXCVAR_DEFINE_INT32(wwe2k14_scene_start_wait, -1, "wwe2k14",
                     "S110 ENTRWAIT2: the game's scene start (an entrance, a match with no entrance) waits behind its loading card until our scene's loads are done, so its own fade "
                     "in runs over a drawn scene. -1 = on in normal play, off in replay / det mode and in input-script runs; 1 = on (a check run); 0 = off")
    .range(-1, 1);

// S114 PADVIS: declared by src\touch_padvis.h; defined here by hand (as ENTRWAIT2 above).
REXCVAR_DEFINE_BOOL(wwe2k14_menu_touch, true, "wwe2k14",
                    "S114 (Android): touch on the menus (tap to pick, tap again to go in); the touch controls hide on the menus and a corner icon "
                    "brings them back, the pause keeps them. Off = the touch controls show everywhere and touching the menus does nothing. The "
                    "phone launcher's MENU TOUCH");

// S115 HOOKWAIT (adopted from upstream v0.5.4.2): declared by src\renderer_game\frame_tick.h; defined here by hand (as ENTRWAIT2 above).
REXCVAR_DEFINE_BOOL(wwe2k14_record_after_release, true, "wwe2k14",
                    "S115 HOOKWAIT: the scene record's build (every contributor's Emit, the check, the hand-over to the renderer) runs after the game releases its "
                    "update threads, not while they wait at the frame barrier; the present only takes the inputs. Off = the whole build at the present, as before");

// S151 TIP: declared by src\gfx_menu.h; defined here by hand (as ENTRWAIT2 above).
REXCVAR_DEFINE_BOOL(wwe2k14_tip_indonesian, true, "wwe2k14",
                    "S151: the loading screen's tip and labels (the CLoadingScreenResourceManager text getter) are answered from the Indonesian "
                    "translation file when Indonesian is on. Off = the game's own leaf text, as before");

// S156 CROWDGPU: read through the switch table (rdr_switches.h kCrowdGpu, PerFrame); defined here by hand (as ENTRWAIT2 above).
REXCVAR_DEFINE_BOOL(wwe2k14_crowd_gpu, true, "wwe2k14",
                    "S156: the crowd pose and cull run as compute passes on the GPU (once per class and palette, one cull dispatch a frame). "
                    "Off = the CPU pose and CPU instance rows, exactly as before; a device that cannot dispatch falls back the same way");

// S175: declared by src\entrance_heartbeat.h; defined here by hand (as ENTRWAIT2 above).
REXCVAR_DEFINE_BOOL(wwe2k14_entrance_heartbeat, true, "wwe2k14",
                    "S175: log only. One heartbeat line a second while a scene start is armed or the entrance scene is up "
                    "(start-wait gate, present rate, crowd census), plus a bounded grapple snapshot after an Auto Reverse "
                    "pair skip whose wrestlers never move again. On for this beta; off silences the lines");

// S175: declared by src\frame_stats.h; defined here by hand (as ENTRWAIT2 above). The launcher never sets it.
REXCVAR_DEFINE_BOOL(wwe2k14_entrance_watchdog, true, "wwe2k14",
                    "S175: the entrance watchdog (src\\entrance_watchdog.h). In a 60 fps entrance that has been up over 45 s "
                    "with presents starved under 15 a second while the guest still runs over 50 fps, the host draws one "
                    "picture per two vblanks for the rest of the session and the next entrance runs at the stock 30. "
                    "Off = the pure diagnostic A/B (the heartbeat probe without the intervention)");

// S172: read through the switch table (rdr_switches.h kCrowdGpuForceWeak, PerFrame); defined here by hand (as ENTRWAIT2 above).
REXCVAR_DEFINE_BOOL(wwe2k14_crowd_gpu_force_weak, false, "wwe2k14",
                    "S172: diagnostic only. The weak Mali class (G31/G51/G52, Mali-T) and a Mali driver below Vulkan 1.2 never dispatch "
                    "the crowd compute (crowd_gpu_guard.h); this forces the dispatch back on to prove the guard is what changed a result. "
                    "The launcher never sets it");
