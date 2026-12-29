# Death Mountain hand-made level Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** One hand-made 250 m Death Mountain map (Trail, then Goron City, then Crater, climbing inward) with timed gates and timed chests, as a stage the orchestrator can load.

**Architecture:** A layout file in this session's tool folder is turned into the ground table, tiles, collision and Banc by the existing stage builder; the dressing copy dresses each part with its own prop table. The host gets three per-map additions: no wrap, no ground outside the square, and a per-map events file for gates and chests.

**Tech Stack:** Python 3 (numpy, scipy, PIL) with `D:\Games\Emulators\triforce-tools\tools\python\python.exe -B`; C host code checked with llvm-mingw clang `-fsyntax-only`.

**Spec:** `docs/superpowers/specs/2026-12-09-death-mountain-handmade-design.md`

## Global Constraints

- Tools live in `D:\Games\Emulators\triforce-tools\survivors_tiles\mountain\`; shared tools are imported, never edited.
- Square: period 250 m, low -125, 1024 texels (0.244 m); collision parts X1/X2 by Z1/Z2 (`make_climb_stage.collision`).
- Gate times 200 s and 400 s (1/3 and 2/3 of 600 s); chests at 0, 200, 400 s.
- Cliffs between parts at least 8 m; cliff blur at most 0.35 m; walk rule 1.5 inside each part; no dead ends.
- Host: the worktree is shared; `git diff` a file before editing it; never stash, checkout or reset. Lost Woods behaviour unchanged.
- No test suites, no game runs, no builds: tool checks and `-fsyntax-only` only. The orchestrator builds and runs.
- Code comments: none, or one short line. No two comment lines in a row.
- No commits by this session in the shared worktree (the orchestrator collects the work).

## Review Focus

- A spawn ring round Link near the outer wall: enemies appear only inside the square (Task 3 bounds test).
- Link standing on a gate ramp when the gate actor is placed at run start: the gate is placed only if Link is over 4 m away; else it waits (Task 4).
- A run reloaded after death: gates and timed chests start again from the run clock (Task 4: state resets when `survivors_run_seconds()` goes back below the last time seen).
- The gate actor refused or not found: a log line, and the chest still appears at its time (Task 4).
- Lost Woods ini with no new keys: `survivors_map_scroll_tile()` returns the shared `scroll_tile`, `survivors_map_events()` returns "" (Task 3 test).

---

### Task 1: Layout and height table

**Files:**
- Create: `mountain/dm_layout.py`, `mountain/make_handmade.py`

**Interfaces:**
- Produces: `dm_layout.PARTS` = list of dicts `{'name': 'trail'|'goron'|'crater', 'floors': [(polygon [(x, z), ...], height_m)], 'ramps': [(polygon, (x0, z0, h0), (x1, z1, h1))]}`; `dm_layout.GATES` = `[(x, y, z, yaw, opens_s)]`; `dm_layout.CHESTS` = `[(x, z, at_s)]`; `dm_layout.START` = `(x, z)`; `dm_layout.LAVA` = list of polygons.
- Produces: `make_handmade.heights() -> (H float32 [1024, 1024], part int8 [1024, 1024] (-1 wall, 0 trail, 1 goron, 2 crater), lava bool, ramp bool)`; `make_handmade.check(H, part, lava) -> dict` with `worst` per part, `dead_ends` per part, `gates_join` bool; writes `STAGE/layout.npz` (H, part, lava, ramp) and `STAGE/layout_preview.png`.

- [ ] **Step 1:** Write `dm_layout.py` by hand: Trail outer band (start corner, switchbacks 90 to 106 m in 4 m steps joined by ramps of 11 m per 4 m), Goron City band 116 to 124 m, Crater rim 134 m round a lava pit at 128 m; outer wall 25 m over the highest neighbour; gate ramps G1 (trail top to Goron floor) and G2 (Goron top to crater rim); 3 chest places, one per part.
- [ ] **Step 2:** In `make_handmade.py`, `heights()` paints floors in order with PIL polygon masks on the 1024 grid, ramps as linear height along (x0,z0)->(x1,z1), then blurs cliff edges by 0.35 m only.
- [ ] **Step 3:** `check()` uses `gen_mountain.routes` per part (other parts' cells as bad, start cell = the part's first floor centre) and `gen_mountain`'s bridge test for dead ends; `gates_join` = a walk from START reaches every part with gates open.
- [ ] **Step 4: Run** `python -B make_handmade.py --check D:/Games/Emulators/triforce-work/dm_v04`. Expected: each part `worst <= 1.5`, `dead_ends 0`, `gates_join True`, cliffs between parts `>= 8 m` (printed min), preview written. Look at the preview.

### Task 2: Stage, dressing per part, events file

**Files:**
- Modify: `mountain/make_handmade.py` (add `build(stage)`), `mountain/dress_mountain.py` (read `STAGE/layout.npz` when present; per-part prop tables; walk check per part), `mountain/zones.py` (add `PARTS_PROPS` for goron and crater from Trail-placed kinds)
- Create: `triforce-work/dm_v04/load_stage.ps1` (copy of dm_v03's, names changed, ini lines below)

**Interfaces:**
- Consumes: Task 1 `heights()`, `check()`, `dm_layout.*`; `make_climb_stage.materials/write_tiles/collision/run_patched`, `strip_banc`.
- Produces: `dm_v04/play/` (tiles, collision, Banc with StartPos at `dm_layout.START`, bakes), `dm_v04/root/survivors_ground_DeathMountainTrail_01.bin`, `dm_v04/root/survivors_events_DeathMountainTrail_01.txt` with lines `gate <s> <x> <y> <z> <yaw> Obj_DeathMtTrail_BrokenRock_A_01` and `chest <s> <x> <z>`.
- Ini lines the loader adds: `DeathMountainTrail:ground=survivors_ground_DeathMountainTrail_01.bin`, `DeathMountainTrail:scroll_tile=0`, `DeathMountainTrail:events=survivors_events_DeathMountainTrail_01.txt`, `DeathMountainTrail:chest_start=0`.

- [ ] **Step 1:** `zones.py`: goron table = Goron_Prop_A_14/15/16/17/65, Base_A_04/21, Prop_A_02..05 (Trail-placed, read 2026-12-08); crater table = DeathMtCrater_Cliff_Rock_A_08/11/12, DeathMtTrail_Rock_A_01/07/08, Cliff_A_08.
- [ ] **Step 2:** `build(stage)`: materials per part (trail 42/41/170; goron and crater: read the Trail tscb material list first and use 46/39 only if present, else trail's), tiles, collision, Banc stripped with StartPos moved, events file.
- [ ] **Step 3:** `dress_mountain.py`: with `layout.npz`, each prop uses its part's table; no props on gate ramps; walk check per part.
- [ ] **Step 4: Run** `python -B make_handmade.py D:/Games/Emulators/triforce-work/dm_v04` then `python -B dress_mountain.py D:/Games/Emulators/triforce-work/dm_v04`. Expected: start ground within 0.5 m of StartPos y; tiles and collision match the table to 0.01 m; dressing exit 0 with every part `ok`; live mod files' times unchanged.

### Task 3: Host per-map no wrap and bounds

**Files:**
- Modify: `host/survivors.h:86` (tiled[] gains `double scroll_tile; int has_scroll; char events[128]; int chest_start, has_chest_start;`), `host/survivors_config.c:404-409` (parse `scroll_tile`, `events`, `chest_start`), `host/survivors_scroll.c:170,296`, `host/survivors_ground.c:243`

**Interfaces:**
- Produces: `double survivors_map_scroll_tile(void)` (the tiled map's own value if set, else `scfg.scroll_tile`); `const char *survivors_map_events(void)` ("" if none); `int survivors_map_chest_start(void)`; `int survivors_map_bounded(void)` (1 when the tiled map's scroll tile is 0 and it has a ground table).

- [ ] **Step 1:** Replace `scfg.scroll_tile` with `survivors_map_scroll_tile()` in `survivors_scroll_tile` (line 170) and the scroll tick (line 200). `terrain_feet` (line 296) holds x, z 0 when `scfg.terrain_center == 2 && survivors_tiled_map` (the hold stays on this map without the wrap).
- [ ] **Step 2:** `survivors_ground_place`: when `survivors_map_bounded()`, return 0 for `|x| > 125 - 2` or `|z| > 125 - 2` (the table's period/2 from its header, not a constant).
- [ ] **Step 3:** `survivors_chests.c` `chest_start`: `n = survivors_map_chest_start()`.
- [ ] **Step 4: Check** `clang -fsyntax-only` with `-Ihost -Igpu/vk -Inx2 -Ithird_party/a64-kit/rt -I/d/Games/Emulators/triforce-work/sa/gen` on each changed file. Expected: no errors. Then a small C check (scratchpad) that parses an ini with only Lost Woods keys and one with the three new keys: Lost Woods gives the shared scroll_tile, "" events, chest_start 2.

### Task 4: Host timed gates and chests

**Files:**
- Modify: `host/survivors_chests.c` (events: load, tick), `host/survivors.h` (no new export beyond Task 3)

**Interfaces:**
- Consumes: `survivors_map_events()`, `survivors_run_seconds()`, `survivors_create_turned(c, name, pos, 1.0f, yaw)`, `survivors_actors_named(c, name, pos, 2.5f, out, 8)`, `survivors_actor_remove(c, actor, "gate")`, `survivors_chest_spawn(pos)`.

- [ ] **Step 1:** Load the events file from the Survivors folder when `survivors_map_events()` changes (up to 8 lines; bad lines logged and skipped).
- [ ] **Step 2:** In `survivors_chests_tick`: at run time below each gate's time, place its actor once Link is over 4 m from it, then find its id (as `survivors_props.c` lines 336-345); at its time remove it and log `survivors: gate opened at <s> s`. A chest line places `survivors_chest_spawn` at its time (y from `survivors_ground_at`). Reset all when the run clock goes back.
- [ ] **Step 3: Check** `-fsyntax-only` on `survivors_chests.c`. Expected: no errors. A scratchpad C check of the line parser: the two sample lines parse to the right numbers; a short line is refused.

### Task 5: Hand-over

- [ ] **Step 1:** Update the wiki note `D:\Games\Emulators\triforceVR\notes\ghidra\death-mountain-level.md` (section "Hand-made stage dm_v04") and the shared notes.
- [ ] **Step 2:** Send the orchestrator READY: load command, the host files changed (so the build has them), what the user tests: the look of each part, gate 1 at 3:20 and gate 2 at 6:40, the 3 chests, the outer wall, no enemies outside the square or in closed parts. **Not verified** until that run: the gate actor's collision and its removal.
