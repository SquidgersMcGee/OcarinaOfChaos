# Survivors: progress file and the way back to the Chamber — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Keep what the player earns in `survivors_progress.ini`, and end every level (win, Game Over Quit, or the player's choice) in the Chamber of Sages.

**Architecture:** A new host module reads and writes the progress file. One request, `survivors_chamber_ask`, sends Link to the Chamber: the present thread (`hos_save_files_frame`, which owns the save folder) copies the Chamber save into the run's slot and loads it, from play through the stone's no-title load, or from the title through the Survivors tab's load. The win, the Game Over Quit and a new menu button all make that one request.

**Tech Stack:** C (host, llvm-mingw), C++ (Vulkan menu, ImGui), Python test scripts that compile C stand-ins.

**Spec:** `docs/survivors-hub.md`, "Keeping progress and going back to the Chamber (design, 2026-12-04)".

## Global Constraints

- Builds only with `powershell -NoProfile -ExecutionPolicy Bypass -File D:\Games\Emulators\triforce-tools\update_triforce.ps1`, in a visible Terminal tab, after checking and creating `D:\Games\Emulators\triforce-work\BUILD.LOCK`; delete it after. No build until every task is done.
- No test runs unless the user asks. Write the tests; ask before running even the new one. Never run `tests/run_all.py` unasked.
- No commits unless the user asks.
- Other sessions edit this worktree. Before editing a file, run `git status` and `git diff` on it, and do not undo their changes.
- No comments except the kinds allowed in the user's CLAUDE.md (units, a bare number's meaning, a rule in another file). No block comments.
- Paths UTF-8; no `CP_ACP`.
- `MKWVK_API_VERSION` bumps only if `MkwVkHost` or `MkwVkRenderer` changes. A new `HOS_OPT_*` number is not such a change.
- Write every game finding (the Game Over text, the load from play) into `D:\Games\Emulators\triforceVR\notes\ghidra\` or `docs/survivors-hub.md` with a status word.

## Review Focus

- **Quit from the Chamber itself** (the hub run's own Game Over or back-to-title): it must go to the title as now, not load the Chamber again in a loop. Test in Task 3.
- **A second request while a load is under way** (win timer fires, then the player presses Return to Chamber): only one load. Test in Task 2.
- **The progress file missing, empty, or with an unknown line:** starts from zeros, keeps unknown lines on the next write. Test in Task 1.
- **A crash between write and rename:** the old file stays whole. Test in Task 1 (the `.tmp` left behind is ignored on read).
- **The Chamber save missing** (`user-survivors-chamber` absent): the load falls back as `survivors_level_start` does (the first level's save, then `survivors_hub_tick` sends Link on). Logged, no crash. Test in Task 2.

---

### Task 1: The progress file

**Files:**
- Create: `host/survivors_progress.c`
- Modify: `host/survivors.h` (declarations), `nx2/build.py` (add the new file wherever `survivors_hub.c` is listed)
- Test: `tests/survivors_progress_test.c`, `tests/test_survivors_progress.py` (pattern: `tests/test_save_files.py`, which compiles a C test with `--cc gcc`)

**Interfaces:**
- Produces:
  - `typedef struct { int tokens; int medallions[6]; int upgrades[64]; unsigned levels_open; unsigned beaten[6]; unsigned characters; } SurvivorsProgress;` (medallion order: Forest, Fire, Water, Shadow, Spirit, Light; `beaten[level]` one bit per difficulty Easy..Heroic; `levels_open` and `characters` one bit each)
  - `int survivors_progress_load(const char *dir, SurvivorsProgress *p)`: 1 read, 0 no file (p is zeros, Lost Woods open: `levels_open = 1`)
  - `int survivors_progress_save(const char *dir, const SurvivorsProgress *p)`: writes `<dir>\survivors_progress.ini.tmp`, then `MoveFileExA(..., MOVEFILE_REPLACE_EXISTING)`; 1 done
  - `SurvivorsProgress *survivors_progress(void)` and `void survivors_progress_changed(void)` (the live copy and a save of it; later plans call these at pickups, wins and purchases)

- [ ] **Step 1: Write the failing test** `tests/survivors_progress_test.c`: save then load gives the same struct; load with no file gives zeros and `levels_open == 1`; a file with an unknown line `foo=3` loads, and after a save the line `foo=3` is still there; a stray `survivors_progress.ini.tmp` with junk does not change what load returns.
- [ ] **Step 2: Write `tests/test_survivors_progress.py`** that compiles `host/survivors_progress.c` with the test and runs it in a temp folder.
- [ ] **Step 3: Ask the user whether to run it.** If yes: `python -I -B tests/test_survivors_progress.py --cc gcc`, expected FAIL (no source yet).
- [ ] **Step 4: Implement `host/survivors_progress.c`.** Format: one `key=value` per line, keys `tokens`, `medallion.forest` .. `medallion.light`, `upgrade.<n>`, `levels_open`, `beaten.<level id>`, `characters`. The directory is the one holding the `user-survivors-*` folders (`base_dir`'s parent, from `save_files.c`).
- [ ] **Step 5: Load at the first Survivors start.** Call `survivors_progress_load` once from `survivors_level_start` (`host/survivors_levels.c`), log `survivors: progress: loaded (tokens N)` or `no file, a new one`.
- [ ] **Step 6:** If the user said yes in Step 3, run the test again. Expected: PASS.

### Task 2: One request that loads the Chamber

**Files:**
- Modify: `host/save_files.c` (`hos_save_files_frame`, around the `ask >= HOS_FILES_ASK_SURVIVORS` block), `host/survivors_levels.c`, `host/survivors.h`
- Test: extend `tests/save_files_host_test.c` (it compiles `save_files.c` against stand-ins)

**Interfaces:**
- Consumes: `survivors_level_start(base, choice)`, `survivors_hub_load()`, `hos_oot_autoload_survivors()`, `SURVIVORS_HUB`, `SURVIVORS_ASK_STRIDE` (gpu/vk/survivors_select.h)
- Produces: `void survivors_chamber_ask(int64_t at_ns, const char *why)` (any thread; at or after `at_ns` the present thread loads the Chamber; a second ask while one is waiting or loading is dropped and logged)

- [ ] **Step 1: Write the failing test** in `save_files_host_test.c`: two asks give one `survivors_level_start(base, character * SURVIVORS_ASK_STRIDE + SURVIVORS_HUB)`; with a level live the stand-in `survivors_hub_load` is called once; with no level live the stand-in `hos_oot_autoload_survivors` is called once; an ask with `at_ns` in the future does nothing before that time.
- [ ] **Step 2: Ask the user whether to run** `python -I -B tests/test_save_files.py --cc gcc --cxx g++`. If yes, expected FAIL.
- [ ] **Step 3: Implement.** In `hos_save_files_frame`, take a waiting ask whose time has come; the character stays `survivors_character()`. The no-title load from play today runs only when `survivors_hub_live`; let it run whenever a level is live. Read the current `survivors_hub_load` first: another session changed it on 2026-12-04.
- [ ] **Step 4:** If allowed, run the test. Expected: PASS.

### Task 3: Game Over Quit goes to the Chamber

**Files:**
- Modify: `host/survivors_levels.c` (`survivors_level_end`), `host/survivors_death.c` (its top comment's Quit line)

**Interfaces:**
- Consumes: `survivors_chamber_ask` (Task 2), `survivors_level_hub()`

- [ ] **Step 1: Write the failing test** (in `save_files_host_test.c` or a new small C test of `survivors_level_end` with stand-ins): a level run ending asks for the Chamber and does not set `HOS_OPT_SURVIVORS_BACK`; a hub run ending sets `HOS_OPT_SURVIVORS_BACK` as now and does not ask.
- [ ] **Step 2: Implement.** In `survivors_level_end`, read whether the run was the hub before clearing `live`. Level run: `survivors_chamber_ask(0, "quit")`. Hub run: as now. The title shows for a moment, then the Chamber loads through the Survivors tab's load.
- [ ] **Step 3:** If allowed, run the test. Expected: PASS.

### Task 4: A win goes to the Chamber

**Files:**
- Modify: `host/survivors_waves.c` (the two "run won" places: boss room `room_won = 1` near line 640, field boss `won = 1` near line 762; not the `zone->endless` case)

- [ ] **Step 1: Implement.** At each, `survivors_chamber_ask(now + 5000000000LL, "won")` (5 s, my call: time to see the boss fall). Log `survivors: won: the Chamber in 5 s`.
- [ ] **Step 2: Check by reading:** an endless zone never asks; the boss room and the field boss each ask once a run (both sit behind their own `won` flags, reset at a new run).

### Task 5: "Return to Chamber" in Triforce's menu during a level

My call: Triforce's own menu, not the game's pause menu, because the game's pause stops Link's update and with it our host code (`docs/survivors.md`, "Why no pause").

**Files:**
- Modify: `gpu/vk/vk_api.h` (new `enum { HOS_OPT_SURVIVORS_CHAMBER = <next free number> };`, check the free number by grep), `gpu/vk/vk_menu.cpp` (the Survivors tab while a level plays), `host/save_files.c` (read the option in `hos_save_files_frame`)
- Test: the `tests/` checks that read `vk_menu.cpp` (grep `tests/` for `survivors_open` and `HOS_OPT_SURVIVORS_BACK`); update them in the same change

**Interfaces:**
- Consumes: `survivors_chamber_ask` (Task 2); the menu already knows a level plays when `survivors_in_play` or the host says so.

- [ ] **Step 1: Implement the button.** Shown only while a level (not the hub) plays. On press: `option_set(HOS_OPT_SURVIVORS_CHAMBER, 1)` and close the menu.
- [ ] **Step 2: Host side.** `rx_option(HOS_OPT_SURVIVORS_CHAMBER, 0)` set: clear it, `survivors_chamber_ask(0, "menu")`.
- [ ] **Step 3: Update the source-reading tests** that break; ask before running them.

### Task 6: The Game Over button says "Retry"

Research first; stop and report if not found.

**Files:**
- Research: the `GameOver_00` screen's button text (its message file in romfs, under `Mals/` or the layout's text box). Tools: `D:\Games\Emulators\triforce-tools\` (SARC and BYML readers used for packs in `survivors_hub.c`).
- Modify: a mod under `D:\Games\Emulators\triforce-game\mods\` (romfs file replaced), or a host change of the text at load (as `survivors_hub_stone_no_talk` changes a pack in `survivors_unpacked`)

- [ ] **Step 1:** Find the file and the entry that holds the word "Continue" for `GameOver_00`. Write it in the wiki (`hud-ui-screens.md`) with its status word.
- [ ] **Step 2:** Change only that entry to "Retry", only while Survivors plays if the change is done at load.
- [ ] **Stop condition:** if the text is not found in one research session, report it to the user and leave Continue as is.

### Task 7: Build, then the user plays

- [ ] **Step 1:** Check `BUILD.LOCK`, create it, run `update_triforce.ps1` in a visible Terminal tab, check it every 30 s without progress messages, delete the lock after.
- [ ] **Step 2:** Start `Triforce.exe` detached. The user checks: die and Quit gives the Chamber; die and Retry gives the level again; the menu's Return to Chamber; a win (Lost Woods boss room) gives the Chamber after 5 s; `survivors_progress.ini` appears in `D:\Games\Emulators\triforce-game\`.
- [ ] **Step 3:** Write what was seen into `docs/survivors-hub.md` with status words.

## Not in this plan

- Earning tokens and medallions (pickups, boss drops): the next plan, which calls `survivors_progress()` and `survivors_progress_changed()`.
- Hiding the people not yet unlocked: needs unlocks first; with the next plan.
- A results screen before the Chamber: a proposal in the spec, not decided.
