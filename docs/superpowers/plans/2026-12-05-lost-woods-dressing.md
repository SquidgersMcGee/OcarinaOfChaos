# Lost Woods level dressing: implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** dress the generated Lost Woods level (moss, ivy, small plants, wall-foot logs and mushrooms) by its own shapes,
with nothing that hides the floor from above.

**Architecture:** data only, made by Python scripts in `D:\Games\Emulators\triforce-tools\survivors_tiles\` that read
the generated ground table and write into the test mod `D:\Games\Emulators\triforce-game\mods\survivors-tiletest\`.
One zone map feeds every dressing script. Dense plants go through the foliage files (`.flnt`); bigger pieces go in the
map's placement file (Banc).

**Tech Stack:** the tools' Python (`D:\Games\Emulators\triforce-tools\tools\python\python.exe -I -B`), numpy, zstandard,
the folder's `zsdic_lib`, `byml_write`, `make_foliage.py` format code.

**Spec:** `docs/superpowers/specs/2026-12-05-lost-woods-dressing-design.md`

## Global Constraints

- Nothing over the floor taller than about 1.5 m; nothing hanging over a corridor; no dense forest or big trees on the plateau.
- No change to `host/survivors_props.c`; no new collision.
- The dressing repeats every 250 m with the ground (`survivors_ground_LostWood_01.bin`, period 250, low corner -125).
- Every script writes from a saved base file, so a second run never piles up on the first.
- No unit-test suite runs (the user's rule); each script checks its own output with `assert`s.
- No commits: Survivors work is uncommitted by the user's choice; `triforce-tools` is not a repository.
- Before any game run: `BUILD.LOCK` rule (`CLAUDE.local.md`). Data changes need no build.
- Every finding goes in the wiki (`D:\Games\Emulators\triforceVR\notes\ghidra\`) with its status word, and in
  `docs/survivors.md`.

## Review Focus

- A seed whose walls are lower or rooms smaller: the zone thresholds come from `gen_level.py`'s `FLOOR` 100 and
  `PLATEAU` 108, not from seed 3 alone (task 2 tests a synthetic ground).
- The wrap seams: zones and placements across x or z = ±125 must match (task 2, task 3 asserts).
- The start area: nothing big within 6 m of a StartPos (task 5 assert).
- Frame rate: foliage instance counts and Banc actor counts are printed; the Banc stays under the real map's 2812 actors.
- A rerun with another `PROP_SEED` or density replaces, never adds.

---

### Task 1: Why map pieces show dark (research)

**Files:**
- Create: `survivors_tiles\light_probe_test.py`
- Modify: `D:\Games\Emulators\triforceVR\notes\ghidra\baked-light.md` (finding), `docs/survivors.md`

**Interfaces:**
- Produces: a written cause and the fix rule task 5 follows (for example "Bakeable false", "probes over the floor").

- [ ] **Step 1:** Read `baked-light.md`, `make_probes.py`, `make_floor_light.py`, and one Land_ prop's pack
  (`romfs\Pack\Actor\Land_Kokiri_Mushroom_A_07.pack.zs`) for its light parameters. Write the suspects with status **read**.
- [ ] **Step 2:** `light_probe_test.py` writes the base Banc plus 4 groups of the same mushrooms and one rock 8 to 14 m
  from the start: `Bakeable` true, `Bakeable` false, with the `Phive` key, and an `Obj_` rock as the lit reference.
  Assert the file reads back with 4 groups.
- [ ] **Step 3:** The user plays the level and says which group is lit. Then put the base Banc back
  (`make_props.py` with `PROP_NONE=1`).
- [ ] **Step 4:** If no group is lit, test the probes: run `make_probes.py` for the current ground and play again.
  Write the cause (status **verified** only after a lit result) in `baked-light.md` and `survivors.md`.

### Task 2: The zone map

**Files:**
- Create: `survivors_tiles\dress_zones.py`, `survivors_tiles\test_dress_zones.py`

**Interfaces:**
- Produces: `zones(table_path: str) -> (Z: np.ndarray[int8, n x n], meta: dict)`, codes `PLATEAU=0, EDGE=1, WALL=2,
  FOOT=3, FLOOR=4`; `meta` has `n`, `period`, `lo`. `zone_at(Z, meta, x: np.ndarray, z: np.ndarray) -> np.ndarray`
  (periodic). `ground_at(x, z)` and `slope_at(x, z)` as `make_foliage.py`'s `gen_at` / `gen_slope`.

- [ ] **Step 1:** In `test_dress_zones.py`, build a synthetic 256 x 256 table (period 250): plateau 108 m, one round room
  of radius 30 m at 100 m with a wall at slope 8, crossing the x = ±125 seam. Assert: the room centre is FLOOR; 1 m in
  from the wall foot is FOOT; the wall's middle is WALL; 1 m out from the wall top is EDGE; 20 m out is PLATEAU; the zone
  at x = 124.9 equals the zone at x = -125.1.
- [ ] **Step 2:** Run `python -I -B test_dress_zones.py`; expect an import failure.
- [ ] **Step 3:** Implement: WALL where slope > 2; PLATEAU where height > 104 and not WALL; EDGE = PLATEAU within 2 m
  of WALL; FOOT = the rest within 3 m of WALL; FLOOR the rest. Distances by a periodic distance transform (wrap the grid).
  `--preview` writes `triforce-game\survivors_zones_LostWood_01.png`.
- [ ] **Step 4:** Run the test; expect it to pass. Run with `--preview` on the real table; print each zone's share.

### Task 3: Foliage by zone

**Files:**
- Create: `survivors_tiles\make_dress_foliage.py`
- Base: the current mod `.flnt` files saved once to `triforce-work\foliage_base\`

**Interfaces:**
- Consumes: `dress_zones.zones`, `zone_at`, `ground_at`; `make_foliage.load` and its cell/instance layout.

- [ ] **Step 1:** Place new instances (not copies) per kind by a seeded even scatter, density per zone from one table
  at the top of the script: Undergrowth4 on FLOOR, FOOT, PLATEAU, EDGE; Turf on FLOOR, PLATEAU; Stone on FLOOR, FOOT,
  PLATEAU; Moss on PLATEAU, EDGE, FOOT. Each instance's 9 data bytes are drawn from the real Lost Woods file's
  instances of that kind (their look, size, turn), y on the ground less `SINK` 0.05.
- [ ] **Step 2:** Asserts on the written files: every instance within 0.1 m under the ground at its place; none in a
  zone its kind does not allow; counts printed per kind and zone. Enable the kinds in `ResFoliageScene` as
  `make_foliage.py` does.
- [ ] **Step 3:** The user plays and judges density and look. Moss on the walls themselves only if the Moss data bytes
  are found to turn it (write that finding either way).

### Task 4: Ivy and hanging moss on the walls (research, then place)

**Files:**
- Create: `survivors_tiles\make_dress_walls.py`

**Interfaces:**
- Consumes: `dress_zones`; the light rule from task 1. Produces: Banc entries through `byml_write`, from the base Banc.

- [ ] **Step 1:** Measure the candidate models (as `prop_probe.py` did, `floor_mesh.load`): `Land_IvyClimbable_A_01/02`,
  `Land_LostWood_TillandsiaUsneoides_A_01`, `Land_LostWood_ProceduralIvy_*`, `Land_Kokiri_Cliff_*`. Keep pieces that are
  flat or hang, and fit an 8 m wall. Write the list with sizes in `survivors.md`.
- [ ] **Step 2:** Walk each wall's top edge (EDGE next to WALL) every 4 to 8 m (seeded); place a piece facing out of
  the wall (yaw from the ground's slope direction), hanging no more than 2 m out over FOOT.
- [ ] **Step 3:** Asserts: every piece within 1 m of a WALL texel; none over FLOOR. The user plays.

### Task 5: Wall-foot props

**Files:**
- Modify: `survivors_tiles\make_props.py` (placement only in FOOT; the light rule from task 1)

- [ ] **Step 1:** Clusters only in FOOT, centred 1 to 3 m from the wall: logs and stumps (`Land_LostWood_TreeStump_A_01/03`,
  `Land_Kokiri_GroundDetailPartsB`, `Land_Kokiri_FieldProp_A_29/34`), mushroom groups, ferns. Nothing in FLOOR.
- [ ] **Step 2:** Asserts: every prop in FOOT; none within 6 m of a StartPos; the Banc under 2812 actors with task 4's.
- [ ] **Step 3:** The user plays. Write the result in `survivors.md`.
