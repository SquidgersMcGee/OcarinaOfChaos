# Making a Survivors level: from the real zone to a tested level

How the Death Mountain level is made, step by step, so the same job can be done for another zone. Death Mountain
(`DeathMountainTrail`) is the worked example throughout. Written 2026-12-15. Status words: **done** (run and checked),
**not played** (built, not yet seen in the game), **gap** (missing).

The tools are in `D:\Games\Emulators\triforce-tools\survivors_tiles\mountain\` (called `mountain\` below). Stages go to
`D:\Games\Emulators\triforce-work\<stage>\`. Python is `D:\Games\Emulators\triforce-tools\tools\python\python.exe -B`
(not `-I`: scipy, numpy and numba are in the user site). Findings go in the wiki, `triforceVR\notes\ghidra\`.

The order matters: **study the real zone, design the run, write the layout, check it, build it, dress it, light it,
test it.** Each step below says what it needs, what it makes, and what to change for a new zone.

---

## 1 Study the real zone (do this first, before any design)

The level must look like the game's own place, so the first job is to learn how that place is built. Earlier rounds
skipped this and looked wrong ("rolling hills with a rock texture", dm_v05; holes and black rocks, dm_v07).

1. **Play it and take reference shots.** Load the real zone with the third-person camera and take shots of the views
   you want to match: the paths, the cliffs, the light. How to do this by script: `notes\ghidra\driving-the-game.md`,
   section "Reference shots" (start from a `--user` save; take the stage out of the mod first). Keep the shots beside
   the stage. **Don't** catalogue the real map with the Survivors camera: it sits inside the rock (tried, rejected).
2. **Measure the map's shape.** `mountain\real_maps.py`: the floors, their heights, the path widths, how high the
   walls rise. Results: `docs\survivors-deathmountain.md`, "What the real maps are".
3. **Measure how it is dressed.** `mountain\trail_study.py` reads every real model in the zone's Banc and measures it
   against the ground: size groups, bottom and top against the floor, facing against the path, spacing and overlap
   with neighbours, tiers, how much small stuff stands near walls. `mountain\trail_foliage_study.py` does the same for
   the foliage (Turf, Stone, Undergrowth). Output: `triforce-work\dm_research\study\` (study.txt, study.json,
   study_grids.npz). Write the rules with their numbers in the wiki: Death Mountain's are
   `notes\ghidra\death-mountain-placement.md`.
   - New zone: change the area, scene and the box in both scripts. The size groups (walls, blocks, rocks) come out of
     the data; check them by eye with the stretch pictures they write.
4. **List the atmosphere.** Every actor in the zone's `Static` and `Dynamic` Banc that is not a model: fog volumes
   (`VolumeFogArea` and its `FogParams`), effect locators (`EftLoc_*`: far fog, clouds, steam, smoke), birds, wind
   sounds. And the scene's settings: `WorldMgr/WorldParam/<Scene>` (which palette time table), the palettes in
   `Pack/EnvPalette.pack.zs` (fog 1 and 2, bloom, exposure), `GameBancParam` `HeightMapParam` (the height map the
   height fog reads). Death Mountain's list: `notes\ghidra\death-mountain-atmosphere.md`.

## 2 Design the run (on paper, before any ground)

Write the design in `docs\survivors-<zone>.md` (Death Mountain: `docs\survivors-deathmountain.md`, "The journey").

- **The journey in acts**, each with its time and beat (Death Mountain: the Trail 0:00–3:20, Goron City 3:20–6:40, the
  Crater 6:40–10:00). What the player feels in each: learn, climb, arrive.
- **Gates** that open on time and lead up, **chests** as goals, **landmarks** you can see from far off.
- **Rules from the study**: path widths (the real Trail: 2 to 10 m, median 5; ours 10 to 11 m so there is room to
  fight), bare path middles, cliffs made by wall models over gentle ground.
- Hand-crafted, one act at a time. Act 1 is built and checked before Acts 2 and 3 are relaid.

## 3 Write the layout (one Python file per zone)

`mountain\ascent_layout.py` is the template. Copy it for a new zone and point the tools at it with `DM_LAYOUT`
(`run_stage.py --layout <module>`). Its fields:

| Field | What it is |
|---|---|
| `FLOORS` | walkable floors: name, part, height, shape (`poly`, circle) |
| `PATHS` | ragged paths as control points `(x, z, height, width)` |
| `RAMPS` | slopes between floors; `gate=n` puts gate n at the top |
| `CHASM`, `CHASM_H` | drops and their floor (never walkable) |
| `CAUSEWAYS`, `CONE`, `ISLAND_H` | the crater's own shapes |
| `START`, `START_YAW` | where Link starts (the StartPos) |
| `GATE_TIMES`, `CHESTS`, `LANDMARKS`, `OBSTACLES` | gates (open at s), chests (x, z, s), set pieces |
| `PARTS` | the acts, in order (trail, goron, crater) |
| `K`, `K_PART`, `K_DROP`, `RISE`, `SLOPE_UP`, `NOISE_M` | how the ground rises and falls beside floors. Gentle (`K_PART {0: 1.0}`, `K_DROP 1.2`): the wall models make the cliffs, as in the real zone |
| `WALL_C`, `LIP`, `SHORE` | the outer wall, the rubble lip on drop edges, lava shores |

## 4 Check the layout

```
python -B mountain\make_ascent.py D:\Games\Emulators\triforce-work\<stage>
```

Without `--build` it only checks and draws: every chest and gate reachable with the gates open, each act one piece with
the gates shut, the floor areas, and pictures (`ascent_top.png`, `ascent_views.png`). It must end with
`checks passed`. Two rules hold for every zone, learnt in play: **no step over about 7 m within 1 m** of ground (taller
steps show as holes in the game: the coarse ground versions leave gaps; `limit_steps` enforces it), and **drops stay
sheer** (`K_DROP = K`): Link walks down anything gentler and off the level. When it fails, draw the walkable cells (see the debug in this doc's history) to find where a floor
broke; it is usually a chasm polygon cutting a narrowed path, or an alcove left 1 m from its path.

## 5 Build the stage: one command

```
python -B mountain\run_stage.py D:\Games\Emulators\triforce-work\<stage> [--layout ascent_layout] [--from STEP]
```

It runs these steps in order. `--from` restarts from a step when only a later step changed.

| Step | Script | Makes |
|---|---|---|
| ground | `make_ascent.py --build` (through `make_handmade.build`) | terrain tiles with the real ground materials (`trail_materials`: floor ids 43/41/42/40 with 64 patches, 42/41 near edges, 42/170 on steep ground), collision, ground table, StartPos, events (gates, chests); stops if the checks fail |
| dress | `dress_rules.py` | `kit_look.json`: rising walls in chains with tiers, falling walls on drops, dry trees, block and rock clusters in a 3 m edge band, props, fragments; Acts 2 and 3 keep the planned kit from `kit_plan.json` |
| actors | `dress_mountain.py` (`DM_KIT_PLAN=kit_look.json`) | the Dynamic Banc actors, their light entries (copied from same-kind real actors, at most 2590), rock collision, the walk check |
| foliage | `fol_rules.py` | Turf, Stone and Undergrowth4 `.flnt` files in clumps along floor edges and rock feet (look bytes copied from real instances), and those kinds turned on in `ResFoliageScene` |
| atmos | `atmos.py` | the height map from our ground (so the palette's height fog lies on our floors), the real fog volumes plus one over each act, the far fog and clouds, steam on rising walls, smoke over the drops, birds, wind sound |
| picture | `plan_picture.py` | `plan_act1.png`: the plan from above, one colour per layer, to check by eye |

Check `plan_act1.png`: walls on cliff edges facing the path, nothing standing on a floor, the path middles bare.

**For a new zone, change these in the scripts** (each is a table at the top):
- `dress_rules.py`: the kit tables `RISE`, `FALL`, `BLOCKS`, `ROCKS`, `PROPS`, `TREE` (the zone's own models,
  weighted by their real counts from step 1.3), `BOX` (the act's area), and the rule numbers if the study gave others.
- `fol_rules.py`: `AREA`, `SCENE`, `KINDS` (the kinds the zone's `ResFoliageScene` turns on, with clump sizes from
  `trail_foliage_study.py`).
- `atmos.py`: `AREA`, `SCENE`, `SKY`, `FOG`, `STEAM` from the list of step 1.4, `HM_CODES` (the zone's most common
  values in height-map layers 2 and 6).
- `make_handmade.py` `trail_materials`: the zone's floor material ids (read from its real tiles).
- `make_climb_stage.py`: `MAP`, `AREA`, `SCENE`, `TEMPLATE` (a real tile of the zone).

Measure each material id's slope in the real tiles before using it (median slope, share under 30 deg). Some ids
draw white with a green rim in our stages (Death Mountain's cliff ids 170 and 174, on any slope, though the real game
draws them): leave them out (`make_handmade.py` `cliff_only_on_faces`, `CLIFF_MIN_DEG = 91`). To check any id, paint it
live in the running game (`triforce-tools\survivors_tiles\editor\poke_paint.py`, wiki `level-editor.md`): a white
patch with a green rim is an id the stage must not use.

## 6 Load it into the game

Check `triforce-work\BUILD.LOCK` first (another session may be testing). Then:

```
powershell -NoProfile -ExecutionPolicy Bypass -File mountain\load_stage.ps1 -Stage <stage>
powershell -NoProfile -ExecutionPolicy Bypass -File mountain\load_stage.ps1 -Stage <stage> -Restore
```

It backs up what it replaces into `triforce-work\<stage>_mod_backup` and refuses while another stage of the same area
is loaded (other zones may stay loaded). `-Area` and `-Map` default to Death Mountain.

Check the zone's terrain map size (`tscb_lib.Tscb(...).area` sizes): with `terrain_center=3` (needed by the
map-edge fog fix) a 1000 m map draws no ground unless the patch scale is 100, not 200 (wiki `terrain-detail.md`,
"Patch pool"). Until the game picks it from the map size, test with `TRIFORCE_SURVIVORS_UNIFORM=10000,100,75,-1`.

## 7 Test it in the game

- **Scripted route run** (no asking needed for level stages, the user, 2026-12-15):
  `mountain\dm_route_run.ps1 -Start x,z -Out <folder>`. It copies the level's save, starts Survivors there
  (`TRIFORCE_SURVIVORS_ANYWHERE=1`, no enemies), walks the route with `dm_route_test.py` and takes shots at the
  beats. The save's arrival point overrides `TRIFORCE_SURVIVORS_TEST_START`, so the test puts Link at each beat with
  the live `!pos` (held), from `<stage>\route_beats.json` (name, x, y, z). It does not walk: the camera turns with Link,
  and steering by stick walked him off edges. Walking is proved offline by the walk check.
- **Compare** the shots with the reference shots of step 1.1, side by side. Judge the look only in the game, never
  with the software preview (`look_render.py`).
- The user plays the feature test.

## 8 Record and repeat

Every finding goes in the wiki with its status. The design and the round's results go in `docs\survivors-<zone>.md`.
Then the next act: back to step 2 for it.

---

## Death Mountain: where it stands (2026-12-15)

- Act 1 relaid by the rules, stage `dm_v08`: checks passed; **not played**.
- **Gap**: the terrain's baked light (`bake_gi`) is one real tile's, copied onto every tile (flat light). A per-tile
  bake from our ground (as `make_floor_light.py` does for Lost Woods) is the next light job.
- **Gap**: the crater's walk check fails (worst walk 6.96, the same on dm_v07's ground). Act 3 is to be relaid anyway.
