# Survivors zones: how each level is built and how it differs

Written 2026-12-07 from the game's files (read offline; nothing played). Enemy sets per zone: `survivors-waves.md`,
"Zones". Level order and medallions: `survivors-hub.md`. How Lost Woods was made: `survivors.md` item 7.
Status words: **read** (from a file, named), **seen** (the user in play), **verified** (a test), **guess** (reason given),
**not tested**. Every design idea that is not the user's says **proposal**.
Research scripts (keep them): `D:\Games\Emulators\triforce-work\gen_v22\zone_research\` (`zr_*.py`; outputs `*_out.txt`).
Run from any folder, for example:
`set PYTHONIOENCODING=utf-8` then
`D:\Games\Emulators\triforce-tools\tools\python\python.exe -I D:\Games\Emulators\triforce-work\gen_v22\zone_research\zr_palettes.py LostWood FogEnd`.
Arguments: `zr_palettes.py [names] [regex]`, `zr_bancparam.py scenes [regex]`, `zr_banc_kinds.py area scene [regex] [x]`,
`zr_foliage.py areas`, `zr_terrain.py maps` (`ZR_SIZE=125` picks a tile size), `zr_banc_survey.py area:scene,...`,
`zr_big_land.py area:scene [regex]`, `zr_packs.py actors`, `zr_light_entries.py area:scene`, `zr_bake_layers.py scenes`.
Each ran once with `-I` on 2026-12-07 (verified).

## The recipe: 8 parts every level has

| Part | Lost Woods script (`triforce-tools\survivors_tiles\`) | What must change for another level |
|---|---|---|
| 1 Ground shape | `gen_level.py` (rooms and paths cut in a plateau, 250 m square that wraps), `make_gen_collision.py`, `dress_zones.py` (PLATEAU, EDGE, WALL, FOOT, FLOOR) | `MAP = 'LostWood_01'`, collision file `LostWood/LostWood_Child_X0_Z0`, table name `survivors_ground_LostWood_01.bin`: all hard-coded (read). Shape rules (rooms, plateau 103 m, floor 100 m) are Lost Woods' |
| 2 Ground materials | `gen_level.py` (grass 11, earth 3, rock 27 by slope) | Material ids per zone: table below |
| 3 Floor light | `make_floor_light.py` (the tiles' `bake_gi`), `make_probes.py` (probes, which light only the volume fog) | `MAP`, `SCENE`, the probe grid's origin and size are Lost Woods' (read) |
| 4 Lit plants | `make_dress_foliage.py`, `make_lowtree.py`, `turf_carpet.py` (work folder), `strip_extra.py` (ResFoliageScene switches) | `AREA, SCENE = 'LostWood', 'LostWood_Child'`; kinds and densities per zone (table below) |
| 5 Wall models | `make_dress_real.py` (cliff rocks on wall faces, rocks at the foot, light-map entries) | `WALLS` names Kokiri/LostWood cliffs; `CELLS = ('0_0','0_1','1_0','1_1')` is Lost Woods' light-map grid; other scenes have other grids (table below) |
| 6 Fog | the env palette (`make_fog.py`; from the menu it needs host code, see below), `add_life.py` mist effects (`EftLoc_LostForest_*`; drop `Presence`) | The palette comes from the scene's WorldParam (below); mist kinds per zone |
| 7 Small life | `add_life.py` (`Animal_Kokiri_Insect_A..D`, `EftLoc_Insects_Fly_01`) | Kinds per zone |
| 8 One hazard | Deku Babas placed by the seed (`host/survivors_props.c`, `baba_cell`) | A zone actor (each section) |

Host settings are single, not per level: `scroll_map=LostWood`, `ground=survivors_ground_LostWood_01.bin`,
`scroll_tile=250` in `triforce_survivors.ini` (read). A second dressed level needs them per map (`survivors_camera.c`
line 94 tests one `scroll_map` prefix, read).

## What Lost Woods taught

- Land_ props copied into the Banc take the light of the light-map rectangle their entry points at, in the cell they
  stand in (verified 2026-12-08, rounds 10 to 18: 10 x the real light drew pale, 1 x drew dark; `notes\ghidra\baked-light.md`,
  "Stage gen_v23, round 10" and after). Why the 2026-12-06 test, with entries in the right cell, saw no light: not known.
- A copy that points at a real actor's rectangle keeps that actor's old shadows: black faces next to one bright face, and
  every copy lit differently (seen round 16). `make_rock_light.py` scaled each rectangle's mean, which keeps the pattern.
- Fix (2026-12-08, `triforce-tools\survivors_tiles\flat_rock_light.py STAGE_PLAY [OUT]`, run by `make_map_pool.sh` after
  `trim_props.py`): one flat patch per cell, painted into a free 6 x 6 block square of `uf3`, `un3` and `d0_t0`; every
  entry whose model name has `Rock`, `Cliff` or `GroundDetailParts` points at its inner 2 x 2 blocks. Others keep their own.
  Played: round 16 even but flat and dark; round 17/18 "most other rocks looks good". Values and why:
  - `un3` (BC7, 3 layers) holds the world direction the light comes from: r = world y, g = z, b = x (read: 200 real rocks,
    578700 vertex samples, Banc `Rotate` applied as Rz·Ry·Rx, corr 0.26 to 0.47; against the model's own normals about 0).
    How the shader uses it: not read. With "light from above" in it, round 17/18 rocks looked good to the user; with a
    flat 0.5 they drew flat. The patch holds the real up-facing medians (0.58, 0.45, 0.52),
    (0.71, 0.50, 0.50), (0.46, 0.50, 0.50): light from above, the same on every copy however it is turned.
  - `uf3` (BC6H; colour, sky, bounce): the real lit-rock medians (0.134, 0.255, 0.237), 0.265, (0.020, 0.017, 0.007)
    times `TINT` (2.15, 2.4, 0.5), the middle of the rock-to-moss and rock-to-grass colour ratios in the round 16
    screenshot. `FR_GAIN` scales all of it.
  - `d0_t0` (BC5, twice the size of `uf3`/`un3`): (0.835, 0), the real rock median.
- `GroundDetailPartsB` (a 2 x 2.7 x 0.45 m moss mound) had the same problem: 59% of its 139 gen_v28 copies were more than
  a quarter black (read). It now takes the rock patch. `FieldProp_A_29` and `Lycopodium_A_01` had no black copies.
- Run-time `Obj_BrokenRock_A_01` has no Banc `Hash`, so no light entry (the map gives its own 3 one, read); it was
  taken out of `prop_kinds` / `prop_blockers` (2026-12-08, user's choice). Round 18 had none (log "4 kinds, 2 blocker
  kinds") and still showed a dark rock, so whether it was the dark rock of round 17: not known.
- Cliff-top ground: `make_floor_light.py` `FL_EDGE=1` scaled the plateau's light down to 0.08; the user saw "dark patches
  on terrain on cliffs" (round 18). The pool now runs it with `FL_EDGE=0`.
- A Land_ prop made at run time is only its model: no collision, dark. Obj_ actors have their own body and live light
  (seen 2026-12-03; `survivors.md` item 7, "Props").
- Foliage (`Foliage/Placement`) is lit and needs no light-map entry (read; `baked-light.md`, `terrain.md`). It is the
  safe way to dress a level.
- The floor's light is its tiles' `bake_gi`; probes light only the volume fog (seen 2026-12-03; `baked-light.md`).
- Light-entry limit: over about 2600 light-map entries in a scene, many props draw dark (seen 2026-12-06;
  `baked-light.md`, "Light-entry count limit"; `make_dress_real.py` `MAX_LIT` 2590).
- Cull-list caps: the moss and turf cull lists hold 4096 entries; Survivors patches them to 16384 (verified 2026-12-07;
  `terrain.md`, Moss and Turf). Any kind made far denser than the game's may hit the same cap.
- The wrap needs equal heights on opposite borders: the scroll moves things by whole tiles in x and z, never in y
  (read, `host/survivors_scroll.c` lines 151-152; `survivors.md`, "Island floor").
- The big cliff rocks are open shells: from above, a top edge over lower ground shows paper-thin (seen 2026-12-05;
  `notes\ghidra\rock-walls.md`). They must sink until the open edges are under ground.
- The terrain's detail centre must stay still or patches flicker (verified 2026-12-03; `terrain_center=2`).
- The map's `HeightMapParam` / `VolumeStatsMode` made a kill zone on a new floor; `strip_extra.py` drops them (seen;
  `baked-light.md`, "Scene switches").
- A survivors-* mod's `Pack\EnvPalette.pack.zs` is read once at boot, before Survivors plays, so it is served only in
  a test start with `TRIFORCE_SURVIVORS_ANYWHERE=1`, not from the Survivors menu (read, `host/mods.c` `find`,
  `host/survivors_levels.c`; `env-fog.md`). Since 2026-12-08 `find` serves that one pack at boot too (not built, not
  tested). A level's fog is then a palette of its own added to the pack (`make_fog.py`, `SurvivorsLostWood`) and the
  mod's `WorldMgr/WorldParam/<Scene>` file naming it, so the normal game's map keeps its fog.
- Copied effect actors keep the source map's `Presence` flag; Lost Woods' DryIceHint mist needs
  `DoorOfTime_IsAfter_Ready_Exp` and showed nothing (guess; `env-fog.md`). Drop or check `Presence` when copying.
- Big Land_ props on the floor were removed (`trim_props.py`); edges and canopy are foliage (`make_lowtree.py`
  `LT_EDGE`, `LT_CANOPY`) because foliage is lit (not tested in play, gen_v22).

## Shared data (read 2026-12-07 with the `zr_*.py` scripts)

**Which palette a scene uses** is in `WorldMgr\WorldParam\<Scene>.game__wm__WorldParam.bgyml` (`BasePalette_Bluesky`, or
`DefaultEnvPalette` for dungeons, plus `AreaUniquePalette`) (read, `zr_palettes.py`; WorldParam read inline). Values below
are each palette's own keys; a `$parent` fills the rest (Parent_Field: FogEnd 600, volume fog off; Parent_Dungeon).

| Level scene | Palette (noon) | Distance fog | Volume fog 1 (height fog) | Other |
|---|---|---|---|---|
| LostWood_Child | `LostWood` (one, no time) | 0..150 m, colour 0.063 0.094 0.086 | on, height map, falloff 0.1, absorption 7 | no sun/moon, wind 0..0.75 |
| HyruleField_Child | MainField time table; `MainField_Bluesky_3_Noon` | parent's (0..600) | on, height map, falloff 0.2, near 4, far 1.2 | exposure 14, day cycle |
| ZoraDomain_Child | `ZoraDomain_Child` table: `ZoraDomain_Noon` / `_Night` | 0..600, colour 0 | on, height map, falloff 0.5, far 2 | caustics 600, wind fixed 270 deg 0.75..1.5 |
| DeathMountainTrail_Child | `FixedField_Bluesky_Nature` (8 times); `FixedField_Bluesky_3_Noon` | parent's | falloff 0.3, near 3.5 (over MainField noon) | AreaUnique `DeathMountainTrail_Child` |
| DeathMountainCrater_Child | `DeathMountainCrater_Child` (dungeon) | 0..600 | absorption 7, y offset 115, near 3 | fog noise moves up (y 0.5), wind 3.5..5.5 straight up |
| DesertColossus_Child | `GerudoValley_BlueSky`; `GerudoValley_Bluesky_3_Noon` | parent's | parent's | wind 3.5..7.75 (strongest here) |
| HountedWasteland_Child | `HountedWasteland_BlueSky_Noon` | 0..70 m, colour 0.37 0.43 0.21 | absorption 7, y offset 100, near 8 | the nearest fog of the six; could be borrowed for the desert |
| BottomOfTheWell | `BottomOfTheWell` (dungeon) | 0..600 | absorption 0.67, y offset 150, grey emission 0.69 | ambient 96, exposure 3.2 |

**Foliage** (child owner files; instances; ResFoliageScene kinds on) (read, `zr_foliage.py`, `foliage_out.txt`):

| Map | Moss | Turf | Undergrowth4 | Stone | Other | LowTree / Ornament (top names) |
|---|---|---|---|---|---|---|
| LostWood | 1.94 M | 11.5 k | 159 k | 4.2 k | | Kokiri branches 4.6 k (canopy) / Kokiri plants 1.7 k |
| HyruleField | 2.09 M | 484 k | 592 k | 363 k | Forest 18 k, Undergrowth8 3.6 k | broadleaf branches, Plant_C / Hyrule_Plant_A_03 2 k |
| ZoraDomain | 642 k | 1.8 k | 41 k | 23 k | | 150 / ZoraDomain_Plant_A_01 669 |
| ZoraRiver | 1.50 M | 61 k | 211 k | 134 k | Forest 1.8 k | Plant_C, ZoraFountain branches 1.4 k / 946 |
| DeathMountainTrail | none | 68 k (TurfDensity 1) | 6 k | 86 k | Forest 33 k | Plant_E_01 183 / fairy plants 363 |
| DeathMountainCrater | none | none | 1.8 k | 46 k | | - / fairy plants 363 |
| GoronCity | none | none | none | 49 k | | none |
| DesertColossus | 1.7 k | 179 k (TurfDensity 1) | 4.8 k | 9.4 k | | Gerudo_Plant_A 149 / fairy plants 363 |
| BottomOfTheWell | 403 k | none | 1.9 k | 12 k | | none |

Desert Colossus child uses `DesertColossus_Adult`'s ResFoliageScene (its GameBancParam `FoliageScene`, read).

**Terrain** (`TerrainSceneName` in the scene's GameBancParam; finest tiles with files; material ids by weight)
(read, `zr_terrain.py`, `terrain_out.txt`). All maps' tscb carry the same 90 material records (read); ids above 89 also
occur in the `.mate` files, meaning not known. Material names were not found (no name table in tscb or `Lib\Terrain`).

| Terrain | Finest tiles | Heights 5/50/95 % (m) | Top material ids |
|---|---|---|---|
| LostWood_01 | 16 x 62.5 m | 100 / 108 / 112 | 11 81 %, 27 12 %, 3 5 % |
| HyruleField_02 | 64 x 125 m (+ a few finer) | 0 / 138 / 182 | 0 70 %, 7 14 %, 3 3 % (125 m tiles only; the 16 tiles of 31.25 m give 0 70 %, 2 14 %, 3 6 %) |
| ZoraDomain_Child_01 | 2 x 62.5 m | 0 / 0 / 7 | 46 83 %, 25 7 %, 27 5 %: a small patch near y 0; the Domain stands on models |
| ZoraRiver | 14 x 62.5 m | 94 / 138 / 197 | 7 45 %, 31 11 %, 9 10 %, 5 10 %, 30 10 % |
| DeathMountainTrail_01 | 15 x 62.5 m | 44 / 99 / 232 | 42 67 %, 41 11 %, 170 6 %, 43 5 % |
| DeathMountainCrater_01 | 64 x 31.25 m | 109 / 110 / 126 | 46 75 %, 39 12 %, 174 5 % |
| DesertColossus | 11 x 62.5 m | 94 / 98 / 105 | 18 42 %, 22 37 %, 16 8 %, 17 6 % |
| HountedWasteland | 4 x 62.5 m | 84 / 94 / 98 | 22 84 %, 150 13 % |
| BottomOfTheWell | **no terrain** (no `TerrainSceneName`) | - | - |

**Light-map entries** (`Bake/Scene/<Scene>_G*.bkres`, unique Guids) (read, `zr_light_entries.py`, `light_out.txt`):

| Scene | Cell files | Entries | Bakeable actors |
|---|---|---|---|
| LostWood_Child | 4 (G_0_0..G_1_1) | 1920 | 1923 |
| HyruleField_Child | 282 (G and G1 levels) | 3092 | 3116 |
| ZoraDomain_Child | 4 | 1743 | 1745 |
| DeathMountainTrail_Child | 57 (one G1 cell holds all 989) | 989 | 993 |
| DesertColossus_Child | 20 | 619 | 621 |
| BottomOfTheWell | 4 (G_7_7..G_8_8) | 448 | 462 |

Hyrule Field's own scene has 3092 entries, more than `MAX_LIT` 2590 (`make_dress_real.py` line 29: the most a real
scene has, the Fire Temple). If it draws lit in the game (not checked), the limit is between 3092 and 3497, or it counts
only the entries of the cells loaded at one time. `Game/BakeSceneLayerConfig/<Scene>` lists each cell's `LoadDistance`
(read, `zr_bake_layers.py`, `bake_layers_out.txt`): Hyrule Field 266 G cells, 262 at 0 and 4 at 250, 350, 350 and 500 m
(cells 13-16, z 16-20); Trail 54 at 0, one 500, one 1000; Desert 15 at 0, one 1000; Lost Woods and Zora's Domain all 0.
The G1 cells are not listed. What 0 means (always loaded, or a default distance) is **not known**; the wiki's reading
"all always loaded" is a **guess** (`baked-light.md`). Open question: how many of Hyrule's cells, and so how many entries,
are loaded at once.

## Layout options when a level climbs

Today: the scroll moves Link and nearby actors by whole tiles in x and z when he is past 0.75 tile from the middle; y
is never changed (read, `survivors_scroll.c` 144-177). The ground table wraps both axes (read, `survivors_ground.c`
`table_at`). The renderer's scroll test forces y to 0 and needs the camera move within 1 m of whole tiles, else a camera
cut (read, `gpu/vk/framegen_rows.h` `scroll_jump`). So a climb cannot wrap as it is. Options (all **proposal**):

| Option | What it is | What the code needs |
|---|---|---|
| A Stepped wrap | Wrap in x as now; in z each 250 m square ends H metres higher than it starts; the scroll moves everything back by one square and down by H, so every square looks the same and the ground keeps rising | Scroll: `by[1] = -H` with the z step (`scroll_actor` and the foe and pop lists already add all 3 axes, read). Ground table: a per-period y step in the file and in `table_at`. Collision copies and the 85 tiles (-250..250) built with the neighbours at +-H. `scroll_jump`: accept y = -H. Probe grid tall enough (Lost Woods' is 128 m). Not tested |
| B One-way strip | A long strip (for example 250 m wide, wraps in x, 1000 m long in z) with the boss at the top | Scroll in x only; ground table not periodic in z; collision and lights for the whole strip at once (light-entry limit); the terrain centre held at z 0 today, so it must follow Link without the flicker (`terrain.md`). A run that reaches the top early needs a rule. The Death Mountain Trail tscb itself covers 1000 x 1000 m (read) |
| C Terraces in one square | Flat borders at one height; inside, rooms at 3 or 4 heights joined by ramps and drops | No code change. Feels like climbing only within one square |
| D Climb as backdrop | Flat wrap; height shown by cliffs, lava or water below the paths, far mountains | No code change |

The top-down camera (18 m up, 9 m back, the player can turn it) sees about 25 m of ground (`make_probes.py` header,
read). So a climb shows as steps and walls on screen, not as a long slope (guess, from those numbers).

Which to build first (**proposal**): A. It keeps the endless 10-minute run and the waves as they are, and its changes
are in 4 known places (scroll, ground table, collision copies, `scroll_jump`). B also needs the terrain centre to move,
which is what made the floor flicker (`terrain.md`), and a rule for reaching the top early.

## Lost Woods (done; reference)

Identity: a dark wood of rooms and paths under a canopy. Layout: endless wrap, rooms and paths (`gen_level.py`). Look:
palette above; grass 11 / rock 27 / earth 3; Kokiri cliffs, moss, turf carpet, canopy branches. Hazard: Deku Babas.
The stage it is built in: `D:\Games\Emulators\triforce-work\gen_v22\` (tiles in `romfs\TerrainArc\`, ground table
`survivors_ground_LostWood_01.bin`, `dress\`, `fol\`, overlay `play\`); how to make it again: `survivors.md` item 7.
Open: gen_v22 (fog, floor light, props, edge plants) is made but not played; the fog shows only in a test start (see
"What Lost Woods taught").

## Hyrule Field

- Identity (**proposal**): open rolling grass with few rocks or trees to stand behind (the menu says "Open grass, with
  nowhere to hide", `survivors_select.h`).
- Layout (**proposal**): endless wrap with no plateau: low rounded hills (1 to 4 m), a few rock outcrops and lone trees, wide
  views. Option D for any height. No code change.
- Look (read): MainField day cycle (exposure 14, the brightest palette); materials 0 70 %, 7 14 % (125 m tiles); foliage densest of all
  (Turf 484 k, Undergrowth4 592 k, Stone 363 k); `Land_HrlField_Rock_A_01` 7.2 x 4.5 x 8.1 m (56), `_Rock_B_01`,
  `Land_HrlField_RockGround_A/B_01`, `Obj_Tree_A_01` (20, an Obj_: its own body and light); far mountains
  `Land_HrlField_MiddleMountain_A_01` (408 x 54 x 267 m) and `FarMountain_A_01/02` as a backdrop. Life: birds
  (`EnvironmentalAnimal_Bird_*`, 60), `EftLoc_Insects_Fly_00` (28), fireflies `EftLoc_HrlField_Firefly_01/02` (20).
- Day or night: day. The arena holds hour 12: `time=12` and `time_hold=120` in `triforce_survivors.ini` (read);
  `host/survivors_camera.c` sets the hour through `oot_set_time` when Link comes into the field, when the settings
  change, and again every `time_hold` seconds (read). `survivors_waves.c` `sv_daytime` counts 6 to 17 as day (read).
  Stalchild spawned in the day vanish at once (seen by the user; `survivors-waves.md`, "Day and night").
- Hazard (**proposal**): night falls at a set minute of the run, and Stalchild come. What exists: the hour is one
  setting for the whole run, set from the ini. What would have to change: the run's clock sets the hour (for example
  `time=12` until 5:00, then 0), and `sv_daytime` follows it. Not known: whether a change of hour while Link stands in
  the field changes the palette at once, and whether Stalchild then stay. The map has `StalchildAutoPlacementArea` (4)
  and `ForbidStalchildDivingArea` (169) (read). A night level with `time=0` is planned in `survivors-waves.md` (not tested).
- Open: the grass carpet in the real field covers far more ground than its Turf file (`terrain.md`, Turf: "the carpet is
  not the Turf file"), so what makes it is not known.

## Zora's Domain (the user: a climb up a waterfall system, with water enemies)

- Identity: a climb up pools and waterfalls between rock walls, under the Zora palettes (caustics on).
- Layout (**proposal**): option A, each 250 m square one tier: a pool floor, rock walls, and a waterfall face up to the
  next tier. Or C (3 tiers in one square) first, with no code change, to test the look.
- Look (read): `ZoraDomain_Noon` / `_Night` (caustics, height fog falloff 0.5); Domain terrain is a small patch only: the
  Domain stands on one-off models (`Land_Zora_WallSet_A_*` 25 x 28 x 45 m, `RuinsSet_A_*`, `Stair_A_*`, each used once),
  with repeated `Land_Zora_Cliff_B_03/05` (3 to 5 m), `LimeStone_Wall_A_10` (7.1 x 3.9 m), `LimeStone_Ceiling_A_02/03`,
  `MossDetailParts_A_*` (600). For walls, Zora's River and Fountain have repeated rock: `Land_ZoraFountain_Cliff_H_03`
  (33 x 19 x 13 m, 15 in River), `_H_05/_H_06` (17 and 12 m, Fountain). Waterfalls: `Land_ZoraRiver_WaterFall_Big_A_04`
  (29 x 111 x 30 m) and `_A_03` (56 m high), River map. River terrain rises 94 to 197 m (5/95 %), materials 7, 31, 9, 5, 30.
  Foliage: Domain moss 642 k, River 1.5 M moss and 211 k undergrowth.
- Water actors (read, packs): `Obj_Zora_WaterPlane_A_01` (10 x 10 m model, a `WaterVolume` blackboard),
  `Obj_Zora_WaterFall_A_01` and `Obj_ZoraRiver_WaterFall_B_01` (a `WaterFall` GeneralArea sensor), effects
  `EftLoc_WaterFall_Basin_*`, `EftLoc_Zora_WaterFall_B_02..04`, `EftLoc_ZoraRiver_Splash_01..06`, `EftLoc_InsideTheDekuTree_WaterDrop_00` (27 in the Domain).
- Hazard (**proposal**): deep pools and waterfalls that push back, water enemies of the water zone (`survivors-waves.md`).
  Not known: whether a water plane made at run time (or put in the Banc) gives swimmable water; whether the waterfall
  sensor pushes Link; whether ground enemies avoid water.
- Day or night: the table has Noon (from 5:30) and Night (from 19:30) (read); the arena's hour 12 (Hyrule Field section) gives Noon. Open: the waterfall models are Land_ (dark when copied).

## Death Mountain (the user: a linear climb with lava and other hazards)

- Identity: a steep rock trail up a volcano, lava below, rocks falling from above.
- Layout (**proposal**): option A, each 250 m square a switchback section that rises H metres (the real trail rises from
  y 90 at `MountainTrail_KakarikoSide` to 206 at `MountainTrail_CraterSide`, about 220 m apart in z, read from the
  Banc). B if the run should end at the summit. Paths 6 to 12 m wide between a rock face and a lava drop.
- Look (read): Trail palette `FixedField_Bluesky_Nature` (8 times of day) or the Crater's dungeon palette (fog absorption 7,
  noise rising, wind straight up). Trail materials 42 67 %, 41 11 %; Crater 46 75 %, 39 12 %. No moss,
  little grass (TurfDensity 1); Stone foliage 86 k (Trail), 46 k (Crater), 49 k (Goron City). Walls:
  `Land_DeathMtTrail_Wall_Mountain_A_01` (30.5 x 87.8 x 28.1 m, 11), `Land_DeathMtCrater_Cliff_Base_A_01/02`
  (18 x 11..20 m, 12 and 22), `Land_DeathMtTrail_Base_A_03/05/23` (6 to 12 m); ground pieces `Land_DeathMtTrail_Base_A_04/08/12`
  (hundreds). Smoke: `EftLoc_DeathMountain_Steam_00..02` (28), `EftLoc_DeathMtCrater_Smoke_00/01`, `Eftloc_GoronCity_RiseSmoke_*`.
- Hazard actors (read, Banc and packs):

  | Actor | Map | What the files show |
  |---|---|---|
  | `Obj_FallingRockManager_A_01` | Trail (1, y 239) | drops rocks near a target, aims ahead (`TargetAdvFrame` 70), interval 10..20 frames, range 10 m, own settings, no links |
  | `Obj_FallingRockManager_A_04` | Trail (5) | holds up to 5 `Obj_FallingRock_A_04` (1.5 m), linked to `Reference` actors |
  | `Obj_DeathMtCrater_LavaFall_A_01..03` | Crater (20) | a 36 m lava column, `EnemyAttack` sensor, attack power 2 |
  | `Obj_FireTemple_Lava_A_02` | Fire Temple (2) | a lava spout (`SpoutLava`), attack sensor, attack power 2 |
  | `Obj_FireTemple_FireWallTrap_A_01` | Fire Temple (40) | a fire wall (parent `Obj_FireWall_A_01`), attack power 2, its own `FireWallTrapParam` and AI graph (pack read; the param's values not read) |
  | `MinusObj_EldinHardLavaPlane_A_01` | Crater (1), Fire Temple (19) | a 10 x 10 m hard lava surface on the ground layer: walkable, no attack (read) |
  | `Obj_BombFlower_A_03` | Trail (3), Goron City (7) | bomb flowers |

  Not known: what hurts Link in the Crater's open lava (no damage actor found in its Banc; the collision's surface tags
  are a lead, guess); whether the falling-rock manager works when made at run time and who it targets.
- Day or night: the Trail has a time table; the Crater has one fixed palette (read). The arena's hour 12 gives the Trail's `FixedField_Bluesky_3_Noon` (from hour 9).

## Desert Colossus

- Identity (**proposal**): wide sand under a bright noon sun, sand falling from the cliffs, Leevers coming up from the sand.
- Layout (**proposal**): endless wrap of wide dunes with rock islands and a few sand pits (quicksand). Option D.
- Look (read): `GerudoValley_Bluesky_3_Noon`, wind 3.5..7.75; or the Wasteland's haze palette (fog 0..70 m, colour 0.37
  0.43 0.21). Materials 18 42 %, 22 37 % (Wasteland 22 84 %; that 22 is sand is a guess from the Wasteland). Rocks
  `Land_GerudoValley_Rock_A_01/03/04/06` (2 to 5 m), cliffs `Land_Gerudo_MatsuCliff_F_01` (5 x 8 m), `Land_GerudoValley_Cliff_L_01/M_01`
  (9 x 17 m, Gerudo Valley, 66 and 30), palms `Obj_Gerudo_PalmTree_A_01` (13, an Obj_), `Land_DesertColossus_AntiArea_*` (260),
  far cliffs `Land_DesertColossus_CliffTiling_A_01/02` (271..349 m). Foliage: Turf 179 k at density 1 (sparse dry grass).
- Hazard (read, packs): `Obj_Gerudo_QuickSand_A_01..06` (Wasteland, 6: a height-field body on the `Water` layer);
  `DustArea` (Wasteland, 5 boxes about 40 x 30 x 30 m: an area sensor with sub-layer `Dust`); `EftLoc_DesertColossus_SandFall_00` (20).
  Not known: what quicksand does to Link and enemies; what a `DustArea` changes; whether either works off its map.
  Enemies: Leever and Leever_Big rise from sand (`survivors-waves.md`).
- Day or night: GerudoValley table has noon and night palettes (read); hour 12 gives `GerudoValley_Bluesky_3_Noon` (from hour 9).

## Bottom of the Well

- Identity: dark wet halls of a dungeon under the village, with ReDead, Gibdo and Poe (the graveyard zone, `survivors-waves.md`).
- Layout (**proposal**): rooms and narrow halls (gen_level's rooms and paths, walls taller, no plateau seen from above).
  The Survivors roof cut (`notes\ghidra\camera-view-render.md`) is needed if any ceiling is placed.
- Look (read): no terrain at all; the floor is one-off room models `Land_Well_Room_A_01..13` (up to 72 x 20 x 56 m, each
  used once), `Land_Well_BuildingParts_A_01..05`, pillars `Land_Well_Pillar_A_02` (5.1 m, 72), `Land_Well_FaceRelief_A_01`
  (8.3 x 6.8 m), skulls and pebbles from the Shadow Temple. Palette `BottomOfTheWell` (grey volume fog at y 150, ambient 96).
  Foliage: moss 403 k, stone 12 k. Light: `Obj_Well_CandleStick_A_03` (8), `Obj_CandleStick_A_01` (6) (Obj_: live light, guess
  from Lost Woods' Obj_ finding).
- Hazard (read): dirty water `Obj_WaterPlaneDirty_A_04` (2) with a `WaterFall` area sensor, `EftLoc_BottomOfTheWell_Bubble_PoisonBog_00`;
  hidden floors shown by the Lens (`EftLoc_GlassOfTruth_Floor_A_*`, 10). Shadow Temple: `Obj_ShadowTemple_Guillotine_A_01`
  (attack power 4, 5), `Obj_MoveSpike_A_01/02` (8), `Obj_ShadowTemple_RotateBlade_A_01`, `FallingCeiling_A_01`.
  Proposal: poison bog pools and guillotines. Not known: whether a scene with no `TerrainSceneName` can be given terrain
  (adding the key to its GameBancParam: not tested), or the floor must be built from models (Land_ copies: dark).
- Day or night: one fixed dungeon palette.

## Order of work (proposal)

1. **Hyrule Field next.** It is second in the menu order, it needs no code change (flat wrap, option D), and it is the
   first test of every script without `LostWood` hard-coded. Its light-map grid (282 cells) is the hardest of the six,
   so the generalisation is proven where it is hardest.
   Research questions:
   1. Hyrule's light-map cells: the cell size and how `G` and `G1` cells split an actor's entry (Lost Woods' rule is
      `G_{x>=0}_{z>=0}`, `baked-light.md`); how many cells (and entries) are loaded at once, given `LoadDistance` 0 on
      262 of 266 cells (meaning not known); and whether the scene's 3092 entries all draw lit (the limit).
   2. Which 85 tile records of `HyruleField_02` (881 records over 4000 m; only 5 at 62.5 m) a 250 m floor can use around
      the level's start (`FrontOfLostWoodBridge`, 198 163 310), and the kill zone keys of its GameBancParam.
   3. What draws the field's grass carpet beyond its Turf file (`terrain.md`, Turf).
2. Then Death Mountain (the user's direction; needs option A in the code, see "Which to build first"), then Zora's Domain (the same climb code,
   plus water), Desert Colossus, Bottom of the Well (no terrain: the most open questions).
