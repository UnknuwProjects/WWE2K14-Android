# Loading screen tip, round 3 — the tip bypasses every string getter, and the display site is not pinned yet

## Summary

The loading tip is still English on v0.6.7 ("CATAPULT CATCH FINISHERS", title id 4090, body id 4081), even though both ids sit in the translation file and the payload loads on the phone (11,428 records). Round 2 hooked the last two members of the string-getter family (`sub_82256700`, `sub_822567F8`) and added the "Lacak teks game" toggle, so run 021 could finally settle which getter reads the tip. The answer is: none of them.

The probe ran with the toggle on (log lines 126/138 confirm `--wwe2k14_gfxmenu_probe=true --wwe2k14_gfxmenu_probe_text=true`), and it logged 191 `[gfxmenu] text id` lines — but zero in the loading window (frames 2700-2858), zero `direct text id` lines, and zero ids in 4000-4199. The getters were completely silent while the tip was on screen. So the tip is read straight from the PACH leaf, and no getter hook can ever catch it.

The prepared patch is `work/loading-screen-round3.patch` (not applied). It is a probe, not a fix: three read-only hooks on the loading screen's own class that log when it runs, so the next phone run shows whether that class runs in the tip window and what calls it. The display site itself could not be pinned offline — this report says exactly where the hunt stopped and what phone run would pin it. No address was guessed.

## The tip table, re-verified from the disc

Leaf 10 of `pac/menu/LoadHD.pac` (also in `LoadSD.pac`), read from the extracted tree with `tools/wm30/pac.py`:

- Leaf `p0/10`: 67,212 bytes. Leaf `p0/11`: absent. Per-language leaves exist — `p0/12` Italian (71,044 B), `p0/13` French (75,960 B), `p0/14` German (75,847 B), `p0/15` Spanish (73,811 B) — but there is no Indonesian leaf, so Indonesian falls back to English.
- Layout: `u32` count at +4 (747), then 747 records of 12 bytes at +8 — `{str_off, str_len, str_id}`, little-endian — and the string blob starts at 8 + 12*747 = 8,972. The records run contiguous to the end of the leaf (last record ends exactly at 67,212). Strings are ASCII/UTF-8; the button glyph is the 3-byte UTF-8 sequence for U+E00E.
- The tip on the phone: id 4090 is record 47 (off 15,234, len 25, `CATAPULT CATCH FINISHERS\0`); id 4081 is record 39 (off 13,927, len 275, `Catapult Catch Finishers can be performed by any Superstar/Diva\nthat has a Finishing Move …`). Both are in the payload, and the payload loads (run 020 log line 1396: 11,428 Indonesian strings).
- The table mixes tip ids (4000s) with label ids (16,000s, 25,000s): the first record is id 0, the last is id 25,620. The leaf is shared by about 80 loading screens (`p0`, `p18`-`p46`, `p58`, `p80`-`p102`, `p135`-`p161`).

## What the probe proves (run 021)

Log: `~/workspace/scratch-logs-probe/logs/wwe2k14_021.log`, v0.6.7, probe on. Re-verified independently from the log:

- 191 `[gfxmenu] text id` lines (the `sub_822563F8` hook's format, `src/gfx_menu.h:1087`), 0 `direct text id` lines, 0 ids in 4000-4199, 4081/4090 absent.
- Probe lines by guest frame: below 2000: 43; 2000-2699: 125; 2700-2999: 0; 3000 and up: 23. The getters were totally silent during the loading window (frames ~2700-2858; match start at frame 2858).
- Around the load: a 640x640 movie plays frames 2714-2779; `[gfxmenu] manager state 1->1, 1->8, 8->9, layout=4BBEB074 page=0 menu=2000 ctrl_state=2` at frames 2828-2830; `flow table 41742C84 taken apart by the game` at ~frame 2831; `NtCreateFile 'D:\PAC\MENU\LOADHD.PAC'` at frames 2843-2844 (and again at 4843); sequence 75 -> 9 (in-game) at frame 2858. So the loading screen (menu 2000, layout `p0/2`, page 0) is set up at ~2828-2843 and the tip is picked and shown in that window.

One subtlety, recorded so it is not misread later: the probe only logs ids that fall through to the original — an id in the payload returns Indonesian early with no log line. So the absence of a 4081 log line alone proves nothing. The proof is the combination: the tip shows English while 4081 IS in the file and the hooks answer it. If the tip went through any getter, it would show Indonesian. It shows English, so it goes through no getter.

## What reads and draws the tip (what was found)

### The loading screen is the GN class

- The builder `sub_827E5938` (PE; flat 0x827E0B38) switches on the request id (`[r31+32]`, cases 0-21, jump table) and constructs one loading-screen class per case. Its callees include the `/LOAD/` page functions, one or two each.
- The `/LOAD/GN%02d` page is built by `sub_828079A0` (PE; flat 0x82802BA0, 328 B). Its caller is the GN class constructor `sub_82807D68` (PE; flat 0x82802F68, 192 B), which sets the object's two vtables (`[r31] = 0x82034578`, `[r31+0x1C] = 0x8203456C`) and calls the GN function plus `sub_8281B028`, `sub_8281B518`, `sub_8281B008`, and the lookup `sub_823BF6B8`.
- The GN class vtable at 0x82034578 (PE): slot 0 = 0x828035C0, slot 14 = 0x82803080 (the load method), slot 15 = 0x82803150, slot 16 = 0x828031A0, slot 17 = 0x82803230, slot 21 = 0x4C47414C ("LGAL", a tag, not a function). The load method at slot 14 (flat 0x827FE280, 208 B) compares element names (`[r30+0x34]`, `[r30+0x40]`, `[r30+0x4C]`, `[r30+0x18]`, `[r30+0x24]`, `[r30+0x58]`) against 32-byte and 48-byte records, calling `sub_82C35118`, `sub_82C34588`, `sub_82C517C8`, `sub_82C7B068` — element-name matching and property setup (the surrounding function compares against the `.rdata` strings "MipmapData", "MipmapBiasData", "ShapeName", "TextureName", "MipmapBias", "NumOfData"). The `.pdata` starts in that region are fragments and shared tails (a function starting with a bare `bne` is entered with cr6 preset from a shared head), so `.pdata` start does not mean true function start there; the true logic spans flat 0x827FDF28-0x827FE450.
- All three GN functions are in the codegen graph (generated C++: `wwe2k14_recomp.79.cpp:10286` for the constructor, `wwe2k14_recomp.305.cpp:10370` for the GN function, `wwe2k14_recomp.44.cpp:9386` for the load method), and each has a data word pointing at it (0x82034A30, 0x820345B0) — so they are real, reachable functions, not guesses.

### The /LOAD/ pages are versus screens, not the tip

The `/LOAD/` pattern strings in `.rdata` map to page-builder functions (PE): `/LOAD/G2%02d` -> `sub_82807468`, `/LOAD/GN%02d` -> `sub_828079A0`, `/LOAD/ST00/01/02` -> `sub_82808448`/`82808538`/`828085A0`, `/LOAD/IG%02d` -> `sub_82808938`, `/LOAD/UN%02d` -> `sub_828097E8` + `sub_82809B20`, `/LOAD/UNDF` -> `sub_8280A230`, `/LOAD/ON01` -> `sub_8280A960`, `/LOAD/%04d` -> `sub_8280B480`, `/LOAD/SNT*` -> `sub_8280D820`, `/LOAD/SM%s` -> `sub_82811640`, `/LOAD/SC%s` -> `sub_82811B48`, `/LOAD/WS01` -> `sub_82811D40`, `/LOAD/FSN0`/`FSN%d` -> `sub_82844500`, `/LOAD/SNH0` -> `sub_82A9CF30`.

Decoding those layouts (`p1/2`, `p2/2`, `p18/2`, and a scan of all 221 YXMLBIN leaves in LoadHD.pac) shows they are versus screens — wrestler names and "vs" (`font_smack_lname`/`rname`/`vs`, `font_raw_match_*`, `font_WM1_match_*`, `font_hell_*`, `font_survivor_*`, `font_TLC_*`, `font_cham_*`, `font_WM29_*` at x=320, y ~226-273), plus `nearbg01`-`nearbg05` and `farbg` scenes. None of them carries the tip.

### The layout that holds the tip text (unproven which scene draws it)

`LoadHD.pac` `p0/2` (87,432 B, 60 records, 625 elements, 24 groups), decoded with `tools/menus/yxmlbin.py`: `Draw_Loading_A` (11000) has only match info (`font000`/`font001` `_match`/`_date`/`_locate`/`_title`/`_matchtype`, x 355-359, y 116-164), story text (`font001` `_story01`-`_story11`, x=84, y 211-311), `HD_load_loop`/`SD_load_loop` sets, and `BottomHelpSet` — no tip title or body font elements. The only title plus three centred lines at x=320 in the whole `p0/2` layout are in `DrawCongrat` (11009): `font002` at 320,210 (gold, rgba 0.941/0.627/0) plus `font001` `_01`/`_02`/`_03` at 320,230/244/258. That matches the tip's look (gold title, white body, centred at x=320) and its position, but it is the congratulations scene, not the loading tip — whether the tip reuses those elements is unproven. A scan of all 221 YXMLBIN leaves for four or more centred font elements at x=320, y 180-300 found 68 layouts; the `p135+` ones are lists (`font000` at y=237 plus `font000_01`-`_07` all at y=290), and the `p1`/`p2`/`p10`-`p15`/`p18` ones are the versus screens above. The tip elements have not been found in any decoded layout yet.

### The PACH path is real, and the lookup functions are known

- The PACH path table is a list of 48 `.pac` paths in `.rdata` (0x82001304-0x820017E4), pointed to by a pointer table at 0x8361A528 (48 entries; LoadHD at index 27, slot 0x8361A594) and duplicates at 0x835D5BE4, 0x835D5F0C, 0x835D740C, 0x8361DB7C, 0x8361E2C4, 0x8361E64C. No code references the LoadHD path string directly, and no `lis rX,0x8361` sites exist in `.text` — the table is reached through a register or global, not a direct address.
- The pac-list lookup is `sub_82C51D20` (r3 = pac manager, r4 = asked path, r5 = out descriptor; already hooked in `src/pac_answer_hook.h` — one function, one hook, so it is not hooked again here). It has four direct callers (`sub_82C35E30`, `sub_82C35FC0`, `sub_82C365A0`, `sub_82C36600`), all inside the pac manager module; the last two are called only by the nonblock reader `sub_82C37E48`.
- The PACH record parser byte-swaps 12-byte records in place (flat 0x82C38E78 / PE 0x82C3DC78: walks `[r31+0x4C]` in 12-byte steps, reassembling each word byte by byte), which is the on-disk little-endian to PowerPC big-endian conversion for the `{eid, off, size}` records. Its callers (`sub_82C3DD38`, `sub_82C3DD98`, `sub_82C3DEE8`, `sub_82C3DF80`) are UTF-8/PACH parsing helpers, not the tip reader.

### Negative results (kept, so the next round does not repeat them)

- Immediate-747 scan (`.text`, flat): 12 sites, all `li`/`addi` (`li r4/r5/r8/r10, 747` = word `0x38XX02EB`), no `cmpwi`/`cmplwi`/`mulli` with 747. The q index lists 11 functions using it (PE): 0x826577F8, 0x8269C390, 0x82877240, 0x828E9440, 0x8298BFD0, 0x833EB768, 0x833F7490, 0x833FE230, 0x833FE938, 0x834001F0, 0x83409868. Disassembled, each 747 is a UI element id, a move id, or an id-list entry — not the tip count. The strongest pattern among them, `li r4, <id>; lwz r3, <obj+off>; bl 0x823bf6b8; cmplwi r3,0; beq; stw rX, 0x90(r3)`, uses ids 747, 748, 755, 768, 786 — sequential element ids, not tip ids (4000s). The count is read from the leaf at +4, not a constant, which is why no immediate-747 is the pick bound.
- `li r4, 4000-4199` scan (whole `.text`): 17 sites. The cluster at flat 0x82251F50-0x822525A8 (PE 0x82256CC8 / 0x82256E50, text-manager region) builds (id, value) tables on the stack with tip ids (4058, 4059, 4056, 4057, 4071-4073, …) — a static mapping table, not a display call. `sub_82256CC8` is called by `sub_82257330`, `sub_82257480`, `sub_822575D0`; `sub_82256E50` has a data word pointing at it (0x82000DD4). Neither was pinned as the tip reader.
- No `mulli *,12` in the loading region (flat 0x82800000-0x82820000) or in 0x823Bxxxx. No `divw`/`divwu` magic for /747. PACH/EPAC magics (0x50414348/0x45504143) appear as 0 immediates in the index; the 16-bit halves 0x5041/0x4348/0x4143 also 0 (one 0x4550 hit, unrelated). No `li rX,10` in the loading region — the leaf id 10 is not a literal there, so the leaf is picked through a register or table. No `lis rX,0x8361` anywhere in `.text`.
- `divw`/`divwu` in the loading region: 9 sites (flat 0x82805740, 0x82805CD8, 0x82809D08, 0x8280A0B0, 0x8280A328, 0x8280A3BC, 0x828131E0, 0x8281379C, 0x828137CC). The function at flat 0x82809D90 (5,912 B) is a loading-screen class method calling `sub_823BF6B8` with r4=3/4 and `sub_823BF640` with r4=4 — not the tip.
- "Now Loading": 0 hits in the image — it lives in the PAC, not the XEX, as expected.
- The generated C++ (`~/workspace/scratch-v066-crash/codegen-run/generated/default/`, 343 recomp files) contains no `/LOAD/` string literals and no `0x820014F8` / `0x8361A594` / `0x836F3A50` references — strings and addresses appear only as guest-memory loads.
- The getter family was re-read (`src/gfx_menu.h:1017-1175`): GetString (PE 0x822563F8, flat 0x822515F8, 280 B) is three tiny tag-lookup stubs (`"CHAR"`, `"S3MW"`, `"WPON"` via `sub_82C31CB0` = `component_find_by_tag`, list at [0x839294B8]+32, tag at +4) plus a main body that builds a composite key on the stack and looks it up via `"CHAR"` ([result+0x4C4]), `"WPON"` ([r3+0x4C0]<<2 into a table at 0x836F4B40), and `"SMAT"` (via `sub_82C31C28`). The text manager object is at [0x836F3A50]; vtable slot 6 is GetString; GetString has 0 direct callers in the index (called through the vtable). The probe tail runs only after the original runs, which is why a payload hit returns Indonesian early with no log line.

### Coordinate rule used throughout

Codegen maps VAs flat (VA = image base + file offset). The PE section table puts `.text` 0x4E00 higher (PE `.text` VA 0x250000 / raw 0x24B200), so flat VA = PE VA - 0x4E00 inside `.text`; `.rdata` delta is 0. Verified again here: the PE-mapped word at 0x825DB0C8 is `0x9421FF90` (`stwu`), the flat word at 0x825DB0C8 is `0x409A0008` (`bne cr6,0x825DB0D0`). Two functions were nearly confused by the flat/PE naming collision: `sub_823BF6B8` (flat) is the lookup-by-id used by the loading screen, while `sub_823BF6B8` (PE) is a different function (flat 0x823BA8B8, 160 bytes, 64-byte records). The q index uses PE VAs; `hunt.py` uses flat VAs.

## The patch

`work/loading-screen-round3.patch` — 1 file, 36 insertions, not applied. It adds three read-only probe hooks to `src/gfx_menu.h`, right after the getter hooks:

- `sub_82807D68` — the GN loading-screen class constructor. Logs `[wwe2k14][tiprobe] load screen ctor 82807D68 lr=… frame=…`.
- `sub_828079A0` — the `/LOAD/GN%02d` page function. Logs `[wwe2k14][tiprobe] load screen GN 828079A0 (/LOAD/GN%02d) lr=… frame=…`.
- `sub_82803080` — the GN class load method (vtable slot 14). Logs `[wwe2k14][tiprobe] load screen load 82803080 (vtable slot 14) lr=… frame=…`.

All three call the original first and change nothing; they only log, and only while the "Lacak teks game" toggle is on (the same two cvars as the getter probe: `wwe2k14_gfxmenu_probe` + `wwe2k14_gfxmenu_probe_text`). The tag is `[tiprobe]`, distinct from the getter probe's `[gfxmenu]`, so the two are easy to separate in a log. No new launcher setting is needed — the round-2 toggle already drives these.

## Why the other approaches were not taken

- **(a) Hook the tip display site and substitute Indonesian by `str_id`** — the preferred approach, but the display site is not pinned. The tip table carries `str_id` per record, so the site knows the id and a hook there could substitute the Indonesian text from the payload by `str_id` with the same `Lookup` mechanism the getters use. That is still the right fix once the site is known. It was not implemented because the site is not known, and guessing an address would repeat the v0.6.6 mistake (the 0x4E00 re-target that split a switch and crashed every entrance).
- **(b) Hook the PACH leaf reader** — the reader exists (`sub_82C51D20`, the pac-list lookup, and the nonblock reader `sub_82C37E48`), but it is generic: it serves every file the game opens, and the tip leaf is one leaf inside a whole PAC file that is loaded as a unit. Serving Indonesian text from the leaf reader would mean rebuilding the leaf's packed string blob in memory (lengths change, so every later record's offset shifts) and redirecting the leaf pointer — and the leaf is reached through the PAC buffer plus an offset, not through a pointer the reader hands out. The hook point that would serve the text without a leaf on disk was not found, and the generic reader is the wrong layer to rewrite one leaf's strings.
- **(c) Patch the PAC data itself** — adding an Indonesian leaf (16) or rewriting the English leaf (10) inside `LoadHD.pac`/`LoadSD.pac`. This would work at the data layer, but the PAC lives in the user's ISO, which is read-only here and must never be modified by a build. The launcher would have to patch the PAC at load or install time: copy the 56 MB file, rebuild the leaf with Indonesian strings, and serve the patched copy — a large, fragile change (the leaf table offsets, the EPAC 16 KB header, and the per-language fallback all have to stay consistent), and it would have to run on every install or load. The cost is not acceptable for a tip, and it was not implemented. If the display site cannot be found at all, this stays the fallback, but it needs the user's say-so first — it is a data patch, not a code hook.

## Host verification

- `git apply --check` on the clean `e996b99` tree: PASS. The patch was generated from a scratch worktree at `e996b99` and applies cleanly.
- Presets test: 33 passed, 0 failed. Logs-sweep test: 27 passed, 0 failed.
- The probe hooks compile clean with `g++ -fsyntax-only` against a stub that models the SDK macros exactly as the hook code uses them (`REX_HOOK_RAW`, `REX_EXTERN`, `REXCVAR_GET`, `REXLOG_INFO`, `Frame()`, `ctx`/`base`). The real `src/gfx_menu.h` itself cannot compile on this VM — it needs the ReXGlue SDK headers (`rex/cvar.h` and the rest), which are CI-only, the same ceiling as before. The CI build is the compile check for the real header.
- The three hook targets are all in the codegen graph (generated C++ files listed above), so their thunks should be emitted. Only the CI link proves that — the same caveat as round 2. If the link fails on a missing thunk, drop that hook; the probe is read-only, so dropping a hook loses a trace line, not a feature. Do not guess another address to fill the gap.
- `git status` in the real tree is clean. The patch and this report are the only new files, both under `work/` (gitignored).

## What only the phone can prove

1. **Whether the GN class runs in the tip window.** Install the build with this patch, turn on "Lacak teks game" (LOG DAN UPDATE → DIAGNOSTIK), play one match, send the log. The decisive lines are the three `[tiprobe]` lines with frames in 2700-2858 and their `lr=` return addresses. If the GN class runs in that window, the next round hooks the caller named by the `lr=` — that caller is the display site, and the fix (approach (a), substitute by `str_id`) follows from it.
2. **Whether the tip uses the DrawCongrat elements.** If the load method (`82803080`) runs in the tip window, the follow-up is to log the element names it matches (the names at `[r30+0x34]`/`[r30+0x40]`/`[r30+0x4C]` and neighbours). If `font002` / `font001 _01`/`_02`/`_03` appear there, the tip is drawn on the DrawCongrat elements and the hook goes on the function that sets those elements' text.
3. **If the GN class does NOT run in the tip window**, the loading screen is a different class (one of the other `/LOAD/` page builders), and the probe moves to that class's constructor and load method — the same pattern, different addresses, taken from the builder's switch, not from a guess.

## Phone test

1. Install the build with this patch. Turn on "Lacak teks game" (LOG DAN UPDATE → DIAGNOSTIK). Play one match (any arena, any mode).
2. Send the log. Look for the `[tiprobe]` lines. Note the frames and the `lr=` values.
3. The tip will still be English in this build — this patch only traces, it does not translate. That is expected. The next round turns the trace into the fix.
4. If the tip is Indonesian after this build (it should not be), say so — that would mean a getter read it after all, and the getter probe lines would name which one.
