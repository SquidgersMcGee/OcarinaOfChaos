# Triforce Survivors: work done and roadmap

Read this first when you pick up the Survivors mod. Each roadmap item below is sized for its own session. When you
finish an item, move it to "Work done" and write what you found.

Last update: 2026-12-01.

## What it is

A "survivors" game mode in Hyrule Field. The camera looks down from above. Link attacks by himself. Enemies spawn
around him. The player moves with the left stick and aims with the right stick; holding R (RB, R1) makes the right
stick turn the camera instead. With the right stick at rest Link aims at the nearest enemy by himself (or at the mouse). R3 switches to a third-person view with the game's own camera and controls, the run
going on. Enemies keep their own
Zelda attack patterns; the survivors part adds health, damage numbers, experience and level-up upgrades.

## Where the code is

- Worktree: `D:\Games\Emulators\triforce-survivors`, branch `survivors`. Not the main clone `D:\Games\Emulators\triforceVR`.
- The branch is based on Triforce `main` (v0.8.5.2), not on `vr-support`. No VR code here.
- All Survivors work is **uncommitted** in this worktree. Do not `stash`, `checkout` or `reset` here. A backup of the
  work before the file split is `stash@{0}` ("survivors backup before split 2026-12-01"); do not drop it.
- Two sessions must not edit the same file at the same time, and they share one build folder: build one at a time.
- Search for `(Survivors)`, `survivors_` and `sv_` to find the code.

| File | What |
|---|---|
| `host/survivors.h` | Shared: `SurvivorsCfg`, the state the files share, the functions they call in each other, the `hos_main.c` helpers they use |
| `host/survivors_config.c` | Settings file reading (`survivors_cfg_poll`, `scfg`) |
| `host/survivors_spawn.c` | Enemy spawns (`oot_spawn_test`) |
| `host/survivors_waves.c` | The 10-minute wave table, enemy health per kind (`survivors_waves_tick`, `survivors_wave_life`). Plan and table: `docs/survivors-waves.md` |
| `host/survivors_difficulty.c` | The level's difficulty (Normal, Heroic, Master): the chosen one, health, count and swarm-step factors (`survivors_difficulty`, `survivors_difficulty_set`, `survivors_difficulty_count`, `survivors_difficulty_log`). The Level Select's second step is `draw_survivors_difficulty` in `vk_menu.cpp`. Plan: `docs/survivors-hub.md`, "Difficulty" |
| `host/survivors_camera.c` | Arena check (`hos_survivors_arena`; `hos_survivors_topdown`: the arena in the top-down view), top-down camera and its right-stick turn, the third-person view (`survivors_third_person`), auto-attack timer (`oot_topdown_note`) |
| `host/survivors_move.c` | Pad (`hos_survivors_pad`): R3 view switch (`survivors_view_switch`), the camera stick, the aim; facing, strafe, moving while swinging (`oot_survivors_slide`) |
| `host/survivors_swing.c` | Arm bones and pose, swing timing (`survivors_swing_phase`), the game's trail, `hos_oot_after_anim` |
| `host/survivors_combat.c` | Hits (`hos_oot_damage_entry`), enemy table and health (`sv_foes`), damage numbers' data, the trace |
| `host/survivors_chase.c` | Enemies always attack: sight ranges and leash choices changed in each enemy pack as it loads (`survivors_chase_unpacked`); far enemies come back to just off the screen (`survivors_chase_tick`). on the tiled map the pack's blackboard turns off the slow-down and wall stop that use the old path mesh (`chase_free`, `chase_walk=1`); up to 99 enemies may attack at once. The game keeps the first copy of a file path it decodes in a session, so the files every enemy pack shares under one path (`chase_shared`) get the tiled patch on every map while `scroll_map` is set, and the two enemy tables that other actors' packs hold too (`EnemyBase_BSA`, `PathFindingUserEnemyBase`: the cursed Skulltula family (`Npc_SkullChild_*`, `Npc_SkullDad`), a Hylian, Twinrova's fields) are patched in every pack (`chase_base_table`); the settings are read at start-up, before the first pack (`survivors_cfg_poll` in `game_main`). Fixed 2026-12-05: ground enemies stood in a session that began in the Chamber hub, whose Skulltula child (`Npc_SkullChild_001`, placed for the token shop to come) brought those two tables first, unpatched (wiki `enemy-stand-firstcopy.md`). Scripted runs pass in both orders (hub first, Lost Woods first), and on the stone's path the user saw them attack (2026-12-05). Test log `survivors: chase: diag` every 2 s: still in, to remove |
| `host/survivors_ui.c` | The game's own HUD and buttons cut down in the arena: items, D-pad, minimap, counters hidden (`survivors_ui_placed` from `hos_wide_ui_placed`, `survivors_ui_hide_map`); Y, ZR, L, R, D-pad blocked (`survivors_ui_pad`; ZL passes to the game and sets `survivors_blocking`); the game's A interact, B roll, the Space key B, X blocked (`survivors_ui_interact`) |
| `host/survivors_hud.c` | Screen data for the renderer (`survivors_hud_tick`, `hos_survivors_hud`) |
| `host/survivors_see_through.c`, `host/survivors_see_through_map.c`, `gpu/vk/vk_sv_cut.cpp`, `gpu/vk/sv_cut_spirv.h` | The see-through cut: the host makes a map of the places Link can walk to and stand (`survivors_see_through_hud`); the renderer cuts a circle round Link out of the draws in front of him, only where such a place at his level is behind the pixel (`sv_cut::prepare`, the SPIR-V patch `sv_cut_spirv::patch`). See "See-through cut" |
| `host/survivors_xp.c` | Rupee drops, XP from the wallet, levels, the rupee magnet (Havok body speed), rupee size (`survivors_xp_tick`, `survivors_xp_hud`, `survivors_level_ups`) |
| `host/survivors_levelup.c` | Level-up cards, upgrades, auto items; each card's age (`Upgrade.age`: adult Link's weapons, `docs/survivors-hub.md` "Weapons per age") (`survivors_levelup_tick`, `survivors_levelup_pad`, `survivors_weapons_hit`, `survivors_levelup_hud`) |
| `host/survivors_pause.c` | The pause menu in a level's arena: the weapons and upgrades held, each stat card with the times taken (the HUD's `inv` list, drawn by `draw_survivors_pause`; 2026-12-06, not played), the difficulty and the run's time, then Resume, Restart (the level's save copied again and loaded by the game's own Load, `pause_restart_run`) and Quit (to the Chamber) (`survivors_pause_pad`, `survivors_pause_tick`, `survivors_pause_hud`, `survivors_paused`). Drawn by `draw_survivors_pause` in `vk_menu.cpp` |
| `host/survivors_stats.c` | Each level's stats per difficulty: best time, longest run, runs and wins, kept in `survivors_progress.ini` as `best.<level id>.<difficulty>=`, `longest.`, `runs.`, `won.` (`survivors_stats_begin`, `survivors_stats_again`, `survivors_stats_end`, `survivors_stats_tick`), sent to the menu as `HOS_OPT_SURVIVORS_STAT` (432, `vk_api.h`) and shown on the difficulty page. Details: `docs/survivors-hub.md`, "Level stats" |
| `host/survivors_pedestal.c` | The Master Sword pedestal and its sword (`Land_HrlCity_MasterSword`, made with no turn and stood up each frame by its bone matrix, `sword_stand`, `pedestal_sword_turn`; may show dark, see "Props") in the Chamber hub, at (-11, 0), the Gold Skulltula's spot mirrored, sunk so only its top block shows, with a keep-out circle round it (`survivors_pedestal_keep_out`, from `hub_edge`): made once the first three levels (Lost Woods, Death Mountain, Zora's Domain) are won; A there swaps Link and adult Link and asks the hub's `!banc` again with the new age; one age correction per arrival (`survivors_pedestal_tick`, `survivors_pedestal_reloaded`, `survivors_age_word`). Plan and what is not verified: `docs/survivors-hub.md`, "The Master Sword pedestal" |
| `host/survivors_level_portals.c` | Six level portals round the Chamber hub's edge, one per level, 5 m further out than its sage (table `level_portals[]`: actor, size, turn, height over the floor per row). A within 2.5 m sends `HOS_OPT_SURVIVORS_PICK` 2 + the level's index, and the menu opens on that level's difficulty page (`survivors_level_portals_tick`, `survivors_level_portal_nearer`, `survivors_level_portal_near`). Written, not built or played: `docs/survivors-hub.md`, "The level portals" |
| `host/survivors_relics.c` | The Megaton Hammer, Deku Nuts, Light Arrows, Nayru's Love, Hookshot, Fairy Bow and Ice Arrows weapons (`survivors_relic_use`, `survivors_relics_tick`, `survivors_relics_hud`, `survivors_relics_reset`). Host effects: no game actor. Drawn by `draw_survivors_relics` in `vk_menu.cpp` |
| `host/survivors_tutorial.c` | The tutorial in the Chamber: shown on the first visit (no `done=1` in `survivors_tutorial.ini`, no run or win in `survivors_progress.ini`) or from the stone menu's Tutorial entry (which says Skip Tutorial while it runs). Its steps (`survivors_tutorial_room`, from `hub_portal`), its pad (`survivors_tutorial_pad`) and its box (`survivors_tutorial_hud`, drawn by `draw_survivors_tutorial` in `vk_menu.cpp`). See "Tutorial" |
| `host/survivors_interact.c` | The interaction prompt: which thing Link can use now and its word (`survivors_interact_hud`), drawn by `draw_survivors_interact` in `vk_menu.cpp`. See "Interaction prompt" |
| `host/survivors_actors.c` | The actor keeper: every actor counted from the game's slot pool, both ways from Link's slot (`survivors_actors_tick`, `survivors_actors_named`, `survivors_actors_new`), Link's own item pool left alone (`survivors_actor_pooled`), the actors a launch took (`survivors_actors_own`, `survivors_actors_owned`), the one way to remove an actor (`survivors_actor_remove`, checked and asked again; `survivors_actor_leaving`), lives for our weapons' actors and every rupee, the backup hit for our bombs (`survivors_bomb_fuse_done`) |
| `host/hos_freeze.c` | The freeze watch: no frame shown for `HOS_FREEZE_S` seconds (10) logs every thread's stack (`FREEZE:` lines, `crash_threads.c` `hos_freeze_threads`), the kernel's waits and each game thread's last call out |
| `host/hos_main.c` | Calls the Survivors code from Link's update and from the camera hook (`hos_oot_free_view`); its helpers `oot_load_float`, `oot_singleton`, `oot_gamedata_string`, `oot_set_time`, `oot_put_link_turned` are shared through `survivors.h` |
| `host/save_files.c`, `host/nn_fs.c`, `host/oot_autoload.c` | The mode's own hidden save (`user-survivors`), loaded from the title |
| `gpu/vk/vk_menu.cpp`, `gpu/vk/title_tabs.h` | The title screen's Survivors tab; `draw_survivors` (sword, health bars, damage numbers, hit flashes) |
| `gpu/vk/vk_api.h` | `MkwVkSurvivors`, `MkwVkHost.survivors_hud`, `MKWVK_API_VERSION` 26 |
| `host/rx_backend.c` | Gives `hos_survivors_hud` to the renderer |
| `nx2/oot_patches.py` | The game hooks (after-anim bone pass, damage entry, trace). A change here recompiles `code_hot_*.c` (slow) |
| `notes/ghidra/` in `triforceVR` | Game research. Read `notes/ghidra/AGENTS.md` first. Useful: `actor-spawn.md`, `enemy-damage-actors.md`, `link-sword-attack.md`, `camera-view-render.md`, `hud-ui-screens.md`, `physics.md` |

## One feature, one module

Several sessions work on Survivors at the same time. Two sessions that edit the same file overwrite each other's work.
So every feature lives in its own file, and a session edits only its own feature's file.

- **A new feature gets a new file:** `host/survivors_<feature>.c`, for example `survivors_xp.c`, `survivors_levelup.c`,
  `survivors_bombs.c`, `survivors_waves.c`. The build compiles every `.c` file in `host/` by itself: no build list to edit.
- **Keep the feature's code in its file.** Its state and helpers are `static` there. Only what another file must call
  goes in `survivors.h`.
- **Shared files are small and touched rarely:** `survivors.h`, `hos_main.c`, `gpu/vk/vk_api.h`, `gpu/vk/vk_menu.cpp`,
  `host/rx_backend.c`, `nx2/oot_patches.py`. When a session must change one, it adds lines only (a declaration, one
  call, one field), keeps the change small, and says so in its report. Read the file again just before the edit: another
  session may have changed it.
- **Hooks:** a feature that runs each frame gets one call line from the existing places: Link's update in `hos_main.c`
  (next to `survivors_cfg_poll`), the camera hook `hos_oot_free_view`, or a damage update in `hos_oot_damage_entry`. Put
  the work itself in the feature's file.
- **Settings:** a feature's settings go in `SurvivorsCfg` (`survivors.h`) and `survivors_cfg_poll`
  (`survivors_config.c`). Add fields at the end of the struct and the initializer, so edits from two sessions merge.
- **Screen:** a feature that draws adds its own fields at the end of `MkwVkSurvivors` (`vk_api.h`), fills them in its own
  file, and draws them in its own function in `vk_menu.cpp`, called from `draw_survivors`.
- **New game hooks** (`nx2/oot_patches.py`) recompile the slow `code_hot_*.c` files: add them rarely, and only one
  session at a time.
- **Builds:** one build folder for all sessions. Check `BUILD.LOCK`, build, test, delete it. A build takes every
  session's current files, finished or not: run the fast check on your files first, and tell the other sessions before
  you build.
- **Before a session ends:** its feature's file passes the fast check, and this doc's "Work done" and "Roadmap" say what
  it did.

## Menus and level saves

- Character Select: `draw_survivors_characters` in `vk_menu.cpp`. The models come from the game's own files and are drawn by
  `gpu/vk/vk_survivors_models.cpp`, which includes `vk_salesman.cpp` under another namespace. It only draws while the page shows.
- Level Select: `draw_survivors_levels`. Each card's picture is the JPEG in that level save's `caption.sav`.
- The roster is `survivors_characters` in `gpu/vk/survivors_select.h`. `open` 0 shows the character as Locked. Only Link is
  open: the chosen character does not change the run yet.

Built 2026-12-02, the direct level load not played yet.

- Title tab Survivors (R on a pad) -> Character Select -> Level Select. Drawn by `draw_survivors_select` in `vk_menu.cpp`
  (page `kSurvivorsPage`). The lists are in `gpu/vk/survivors_select.h`: add a level or a character there.
- **All Survivors files are in `<game>\Hyrule Survivors\`** (`survivors_home`, `host/survivors_config.c`):
  `triforce_survivors.ini`, `survivors_progress.ini`, the ground files (`survivors_ground_<map>.bin`, `.rocks.bin`,
  `.walls.bin`, `.floor.bin`), `survivors_seams_<map>.txt`, `maps\<map>\romfs` with `maps\last.txt`, and the saves in
  `saves\`. A relative `ground=` or `prop_seams=` name is read from this folder. The game's first call moves the old
  files from the game folder in (`user-survivors-<x>` becomes `saves\<x>`, `survivors_maps` becomes `maps`); a file that
  is already in the new place is kept, and the old one stays where it was.
- A level's save is `Hyrule Survivors\saves\<id>\save\<account>\slot_00`. `host/survivors_levels.c` copies it to
  `Hyrule Survivors\saves\run\slot_00` at every start, so the original never changes. While a level plays, all save slots and
  `account.sav` are the copy's. The old `user-survivors` folder (now `saves\user-survivors`) is not used.
- **Making a level save: the pickups' "got it once" flags must be on.** While a pickup's GameData Bool `IsGet.<actor>` is
  off, its first touch stops play with Link holding it up and a "You got ..." box. Before a save becomes a level, check
  these 12 are 1 in its `progress.sav`: `IsGet.Obj_Rupee_Green` `0xae1a944a`, `_Blue` `0x818e5801`, `_Red` `0x7637800a`,
  `_Purple` `0x50c65358`, `_Gold` `0x7017ee2f`, `IsGet.Obj_Heart` `0x31b8cfe3`, `IsGet.Item_Bomb` `0x2bb00768`,
  `Item_DekuSeed` `0x29888e1e`, `Item_DekuNut` `0x00c2ee37`, `Item_DekuStick` `0xc4e21ac2`, `Item_Arrow_Normal`
  `0x572701ea`, `Item_FairyBless_MP` `0xb1309073`. Each is stored once as (hash, u32 value), 8-byte aligned: set the u32
  after the hash to 1. **Script:** `triforce-tools\tools\python\python.exe -I triforce-tools\survivors_isget.py
  D:\Games\Emulators\triforce-game` sets them in every level save (backups in `triforce-game\survivors-save-backups\`,
  never in a slot folder: the run copies every file of it); `--check` only reports. Setting them live at a run's start
  does not work (played 2026-12-03). The save layout is in `notes\ghidra\save-file-format.md`. All 6 level saves were
  set on 2026-12-03 (each had red, purple and gold rupees, bombs, arrows and magic off).
- **`IsGet` alone is not enough** (played 2026-12-03: `IsGet.Obj_Rupee_Red` on, in the save and live, and the first red
  rupee ever still showed the box). GameData has a twin struct `0x41f3e410` (name not known) with a Bool for the same
  199 items; it was off for red, purple, gold, bombs, arrows and magic in the level saves, on in a save that had seen
  them. The script now sets the 12 pickups in both structs (24 Bools). Both set: 2026-12-03; the user saw no box after that. The level
  saves were also set to 0 rupees on the way (harmless: the run resets the wallet).
- Survivors mode runs only while `survivors_playing()` is 1: a level started from the menu. For test runs on a normal save set
  the environment variable `TRIFORCE_SURVIVORS_ANYWHERE=1`.
- Mods whose folder name starts with `survivors-` are served only while `survivors_playing()` is 1.
- `survivors_character()` gives the chosen character's number. The shop's ranks follow it. Adult Link (set only at the
  Chamber's pedestal) loads `Hyrule Survivors\saves\<id>-adult` saves when they exist (made 2026-12-06); see `docs/survivors-hub.md`,
  "The Master Sword pedestal".
- Levels (2026-12-03): Lost Woods, Hyrule Field, Zora's Domain (`zorasdomain`), Death Mountain Trail (`deathmountain`),
  Desert Colossus (`colossus`), Bottom of the Well (`well`). Level Select is a 3 x 2 grid (`kSurvivorsLevelCols`); up/down
  move by a row. The four new levels are not stripped (no mod for their maps yet) and start at the map's entrance.
- Death Mountain's level design (2026-12-15): `docs/survivors-deathmountain.md` (research, the Ascent greybox stage `dm_v06`).
- **Making a level, start to finish** (study the real zone, design, layout, build, dress, light, test; for any zone): `docs/level-pipeline.md`. One command builds a stage: `triforce-tools\survivors_tiles\mountain\run_stage.py`.
- Spare area saves (child, not levels), `triforce-game\survivors-area-saves\<id>\` (caption.sav + progress.sav): kokiriforest,
  kakariko, market, hyrulecastle, lakehylia, graveyard, deathcrater, goroncity, zorasriver, zorasfountain, gerudovalley.
  To make one a level: copy it to `Hyrule Survivors\saves\<id>\save\5a3c9e1f0b7d24680000000000000001\slot_00\` and add it to
  `survivors_levels`. Not made: Sacred Forest Meadow (Saria's cutscene on arrival), Gerudo Fortress (no child map),
  Haunted Wasteland (the save did not go through).
- The general facts (save layout and keys, map names, teleport numbers, start points, driving the game) are in the wiki,
  `D:\Games\Emulators\triforceVR\notes\ghidra\` (`save-file-format.md`, `maps-areas.md`, `driving-the-game.md`); the
  script is `triforce-tools\save_tools\make_area_saves.sh`. Write new findings there too.
- How a level save is made, without running there: start `Triforce.exe --user <scratch folder>` with `HOS_CONTROL=<pipe>`
  (the scratch folder holds `save\<account>\account.sav`, `option.sav` and a level's `slot_00`), then with
  `scripts/triforce_ctl.py`: wait for the title, press A four times 1 s apart, `wait in_play`, `teleport <index>` (no
  argument lists them), then Plus, R (System tab), A (Save), Up, A (the dialog starts on Cancel). `slots` shows the slot
  written (a new one, `slot_01`); copy it at once, as the next save writes the same slot.

## Settings

`Hyrule Survivors\triforce_survivors.ini` in the game folder. The game reads it again within 1 second of a change, so no restart.
The full list with defaults is the comment above `SurvivorsCfg` in `host/hos_main.c`. The log lines start with
`survivors:`.

The Graphics tab has a Survivors heading (2026-12-08; Foliage thickness played in round 13: works (user); Ground fog
density not yet reported), saved in `triforce_options.ini`:
- Foliage thickness (`foliage_thickness`): 0 None, 1 Low, 2 Med, 3 High (default, the level's own files). When a
  Survivors level opens a `Foliage/Placement/...` file and the row is not High, `host/mods.c` `survivors_foliage` serves
  `<romfs>/_foliage_<none|low|med>/<same path>` from the survivors mod or the map pool map, if that file is there; else
  the level's own (log `mods: Foliage thickness`). The thinner files: `triforce-tools\survivors_tiles\make_foliage_levels.py`
  (Med 66 %, Low 33 %; None 1 instance a kind, under the ground), in `gen_v23\play\_foliage_*`. LowTree and Ornament
  (trees, ferns) are always the level's own: `survivors_foliage` skips them. The Turf file too (2026-12-08, round 17: a level started at None kept no grass when High was picked in it): the grass carpet is set live by the simulated turf only.
  The grass carpet (the simulated turf: the Turf file is drawn by its blade programs, round 11 log) also changes at once
  (**not built, not played**): `gpu/vk/sim_turf_settings.h` `apply` writes the area's turf density x1.5 (Med) or x3 (Low)
  (a divisor: higher is sparser) and its fade start x0.6 (Med) or x0.3 (Low), and None fade start 0 and minimum blades 0,
  while Survivors plays. Density alone showed no change (user, 2026-12-08): the blade program caps a cell at 96 blades
  (`clamp(trunc(max(r*r*pi, c3[85]) * c3[77] * (1 - fade)), 1, 96)`), which can hide it. The Simulated turf
  page keeps a Survivors level's own edits under "Survivors <map>" (e.g. "Survivors LostWood_Child"), apart from the
  game's own Lost Woods. The thinning alone does not turn on the renderer's own turf lists (`edited_now`).
- The fog files are per stage: `triforce-tools\survivors_tiles\stage_fog.py <stage>` writes fog K (pack, WorldParam,
  GameBancParam, the height map from the stage's ground table) into the stage's `play\`, so its `load_stage.ps1` loads
  them. A boot with no fog pack logs `mods: the Survivors mod has NO fog pack`. Stages gen_v24 to gen_v27 had none
  (2026-12-08: the fog gone).
- Ground fog density (`ground_fog_density`): 0 Low, 1 Med (default, as made), 2 High. Changes at once: `gpu/vk/vk_draw.cpp`
  `survivors_fog_scale` multiplies word 207 of c5 (fog 1's strength, a factor on its whole amount; read from the
  decompiled shader, SPIR-V CRC 78A24EB5) of the env fog compute program `f5a6dff6c92bd83b` by 0.5 or 2 while Survivors
  plays (log `vk: (Survivors) Ground fog density`). **Not played.** The program key was found in `triforce_programs.bin`
  by that SPIR-V; that this program draws the Lost Woods fog is not yet seen in a log.
- Floor fog from above (2026-12-08, **not played**). The blue floor fog is effect set `Env_2DVolume_LostWood_00` (one
  point emitter `Volume`, drawn by `VolumeRenderer`), played by ELink user `Camera` of actor `CameraXLinkControl` (AI
  node `ExecuteCameraEffectControl`), asset `2DVolume_LostWoods`: `Matrix` 4, `BitFlag` 4 (read: `elink2.Product.110`,
  parameter names from its define table at 0x3bc8, values at 0x5ee34). What `Matrix` 4 means and which camera the actor
  follows: not known. Seen (user, round 18): the fog showed in the top view only after the game camera was turned to
  look down in third person (log: state 3 -> 4 at 41.6 s, kept in the top view), and left after the camera went back
  to state 3 (149.4 s), where the game eases its pitch back. `hos_survivors_camera` now also holds the game camera's
  pitch (+0x18c) at atan2(camera_height, camera_back), 63.4 degrees down, in the top view (log `survivors: game camera
  pitch held at`). Culling is not changed by it: the culling planes come from the drawn view. Not addressed: the fog
  covers a patch about 10 m round Link, not the whole view; the emitter's size values are not in its field table.
  Played round 20: the fog shows in the top view. ZL put the camera in state 6 (lock-on) and the fog went; the pitch is
  now held in state 6 too (its yaw stays the game's). The update builds the eye from +0x18c in every state (decompiled
  `main+0x624c80`). **Not played.**
- Fog while blocking (2026-12-08, **not played**). Round 21: the fog still went while ZL was held; the log had no state 6
  (`hos_sv_block_camera` hides ZL from the player camera). The game sets the camera ELink property "2dVolume kind"
  at `main+0x265a074` (in `main+0x2658f80`, read; how often it runs: not known): w8 = (flags `+0x8` bits 0x600 both set and byte `+0x30` == 1) ?
  flag bit 0x1000 : 0, from the object at `*(*(main+0x4c7e740))+0x1e8` `+0xb68`. What that object is, and that this switch
  is what removes the fog: not known. `nx2/oot_patches.py` `patch_volume_kind` calls `hos_sv_volume_kind`
  (`host/survivors_camera.c`) there: in the top view while ZL is held, w8 keeps the value seen before ZL went down. The
  log line `survivors: 2dVolume kind A -> B` shows each change of the game's value (40 at most).
  Played (cliff cap, build 20:51): "No fog on cliffs" (user). So the fog seen follows the palette fog's height map (fog K),
  and the 2dVolume switch is not that fog. Also in: `survivors_block_projection` (`host/survivors_camera.c`, called from
  `host/oot_fov.c` `hos_oot_fov`, where the camera update has stored near `+0x98` and far `+0x9c` and holds the FOV in s0):
  in the top view while ZL is held, near, far and FOV keep the values of the last update before ZL. Reason: the user saw
  the camera zoom with ZL (round 20). That the fog follows the projection: not known. Log lines `survivors: block: game's
  near ... held at` and `projection held for N updates`.
  Played round 22: the fog still went; the hold ran and the game changed near/far/FOV in one block only, and the
  2dVolume switch did not change while blocking. So neither is the cause. Found then (read, romfs and `main.elf`): the
  ZL draw stats swap the full-screen pass `a6bf74bd3ccbde69` for `ed073bd41886141d` and the 960x540 pass `1b464cb9d32aaae5`
  for `6165e361c50f2424` + `b965e5c401ddf473` (`triforce-worklock_stats.txt`). `Pack/Actor/PostProcessingActor.pack.zs`
  `AI/PostProcessingActor.root.ainb` asks `QueryGenericIsGameCameraLockOn` and runs `ExecuteCameraSetDof`
  (`QueryCalcLockOnDoFParam`) and the vignetting overwrite: the lock-on depth of field. The query (`main+0x2a06870`) writes
  bit 0x1000 of u16 `*(main+0x4e20c08)+0x250` to the byte at `[x0+0x20] & ~3`. `hos_sv_camera_lockon`
  (`host/survivors_move.c`, hook in `STRAFE_HOOKS`) writes 0 there in the top view. That the depth of field pass is what
  removes the fog: not known. The boomerang's AI also asks this query (`IsLockOnThrow`): in the top view it now throws as
  without lock-on; not played. Log line `survivors: the game camera's lock-on query answers no in the top view`.
  Played round 23: the fog still went. So the lock-on query is not the cause either. Next: a good and a bad frame compared.
  With `RX_VK_DRAW_STATS=<dir>` set, `sv_fog_dumps` (`host/survivors_camera.c`) writes `<dir>/draw_stats.now` 1 s into each
  block and 3 s after it is let go (4 at most; log `survivors: fog dump N asked`); `RX_VK_DRAW_STATS_PROGS` adds the listed
  programs' buffers to each dump.
  Round 25: no dump fired while ZL was held: `survivors_blocking` went off and on every 16 to 18 projection updates
  during one hold (log `block: projection held for N updates`, 25 lines in a row). The trigger now counts ZL as held
  through gaps under 0.3 s, and each change is logged (`survivors: ZL down/up (the pad | third person | out of the
  arena), N ms after the last change`). `fog_test=N` in `triforce_survivors.ini` (read live) leaves out one top-view
  lock-on or block change at a time (list in `host/survivors_config.c`); `RX_VK_PROGRAM_WATCH=1` logs each program
  the game asks for that starts or stops (`vk: programs at frame N: gone ...; new ...`, `c` = a dispatch).
- Fog kept while ZL is held (2026-12-09, test PASS, **not played**). Cause: the floor fog shows only while the game's
  own camera looks down (round 18). That pitch hold runs in the player camera update (`main+0x624c80`), which does not
  run while ZL is held (3 calls in a 2.9 s hold); the game camera then drops 4.4 m and looks level, and the fog effect,
  which sits on the camera, goes. The drawn top view does not change. Fix: `survivors_hold_game_view`
  (`host/survivors_camera.c`, from `hos_oot_fov`) writes the camera controller's one-update overrides (eye `+0x180`,
  look-at `+0x198`) while ZL is held: look-at as the game has it, eye at the eye-to-look-at offset of the last update
  before ZL. After ZL up it goes on until the game's own eye is back within 0.25 m of that height (90 updates at most);
  without that the fog went for about 6 frames at release (user). Log: `survivors: block: game camera kept looking
  down`. Test: `zl_fog_test.sh` (shared notes folder) shots before, held and 1-18 frames after release; blue minus red
  stays within 2.4 (it drops 16-19 when the fog goes). `TRIFORCE_FOG_TRACE=1` logs the camera each update around ZL
  (`fogtrace`) and the words of the fog effect's objects that change at each ZL change (`fogdiff`). Details:
  `notes\ghidra\floor-fog-2dvolume.md` "ZL removes the fog in the top view".
- No fog on cliff tops (2026-12-08, played: no fog on cliffs, user): `make_fog.py` caps the fog's ground (the height map) at `FOG_TOP`
  100.8 m (`FLOOR_TOP` in `gen_level.py`); cliff tops reach 111.38 m on gen_v28. Run `stage_fog.py` on the stage again
  to use it. This works only if the blue film is palette fog K (it follows the height map); which program draws the
  film is not yet seen in a log.
- Sharp fog edge on open ground (round 20): the height map box was x -125 to 125.8, z -125 to 165.4 (0.33 m texels),
  but Link is scrolled back only past 187.5 m from the centre (`scroll_tile` 250 x 0.75). `make_fog.py` now uses
  0.6 m texels from -228 m: x -228 to 228, z -228 to 300 (the ground table wraps every 250 m). **Not played**; 0.33 m
  texels were played, 0.6 m not.

## Build and test

- Build: `powershell -NoProfile -ExecutionPolicy Bypass -File D:\Games\Emulators\triforce-tools\update_triforce.ps1 -Repo D:\Games\Emulators\triforce-survivors`.
  About 5 minutes. It puts the Survivors build into `D:\Games\Emulators\triforce-game`, over the VR build.
- Fast check (about 1 s a file, no build), from `D:\Games\Emulators\triforce-survivors` in Git Bash. It needs
  `triforce-work\sa\gen` from an earlier build:
  `/d/Games/Emulators/triforce-tools/tools/llvm-mingw/bin/clang.exe --target=x86_64-w64-mingw32 -fsyntax-only -Wno-everything -Werror=implicit-function-declaration -mcx16 -DA64_POLLING -I host -I third_party/a64-kit/rt -I /d/Games/Emulators/triforce-work/sa/gen -I gpu host/survivors_combat.c`
- Check `D:\Games\Emulators\triforce-work\BUILD.LOCK` first; create it before a build or a run, delete it after. See
  `CLAUDE.local.md` in `triforceVR` for the rules.
- Stale objects in the object cache (`triforce-work\objcache`), found 2026-12-10: a fix that is in the source but not in
  the game (the dud bombs came back). Cause: `nx2/build.py` `rekey_depfiles` ran after every compile and cached a `host/`
  or renderer object under the key of the source as it was then; a source edited during the build put the old object
  under the new key, and the next build took it without compiling (a touch does not help: the key is the content). Fixed
  the same day (not committed): `rekey_depfiles` caches an object only when its source and headers were not written after
  its compile started; test `tests/test_object_key_race.py`. Objects cached before the fix can still be stale.
  `D:\Games\Emulators\triforce-tools\move_stale_objcache.py` moves every cached object made from a `host/` or `gpu/` source
  (the name in the object's `.file` symbol) to `triforce-work\objcache_stale_<date>`; lifted `code_*` objects stay. Run
  it, with no `BUILD.LOCK`, right before a build when a fix in `host/` or `gpu/` does not show in the game: dry run first
  (`D:\Games\Emulators\triforce-tools\tools\python\python.exe -I -B D:\Games\Emulators\triforce-tools\move_stale_objcache.py`),
  then the same with `--apply`. The next build then compiles all `host/` and renderer files again.
- Start the game in its own window (`Start-Process`), then the user plays the Survivors tab and closes it.
- Log: `D:\Games\Emulators\triforce-game\triforce_log.txt`, lines with `survivors:`.
- Every game test is as short as it can be. Start the game, press A as often and as soon as needed to get into the run
  (no waiting on the title screen), do only what the test needs, then close the game at once. Do not keep the game
  open to watch it unless the test needs that. Never leave the game open with nothing running: close it and tell the
  orchestrator session.
- Item tests start with the item's in-game upgrades that make it attack more often, the same cards a player can
  take at a level up: `levelup_start=din,din.rate:4,cooldown:4` (the same form for any weapon). Give only the item
  under test. Use no enemies (`waves=0`) unless the test needs them. Do not change the game's speed or clock.

## Work done

| Part | Status |
|---|---|
| Survivors tab on the title, own save | Done |
| Arena hour held (`time`) | Done |
| Top-down camera, follows Link, zoom with `+` and `-` | Done |
| Top-down from a level's first frame | Written 2026-12-07, compiled (fast check), not yet built or played. The user saw third person at a level's start, then top-down. Log of a Lost Woods load: heading locked at frame 3984, `camera the game's while an event plays` at frame 3988, `top-down again` at frame 4022 (Link's state `EvtWait` between): the arrival's own event began after the arena started, and `oot_build_topdown_view` gave every event the game's camera. Now only an event in a boss room (`survivors_boss_room`) gets the game's camera (the boss's intro); the HUD panes are still made again after any event |
| Enemy spawns in a ring (`spawn*`, `ring_*`) | Works; height is wrong (see roadmap) |
| Auto-attack every `attack_ms` | Done |
| Twin-stick: right stick aims, Link moves on while he swings | Done; replaced by the camera turn on 2026-12-04, then back the same day (next row) |
| Right stick: aim, or the camera with R held | Built and played 2026-12-04 (the user: good). In the top-down view the right stick aims again (`survivors_topdown_aim`, dead zone `AIM_DEAD` 9000; it wins over the mouse and the auto-aim, as before); holding R (RB on an Xbox pad, R1 on a PlayStation pad; `BTN_R`, read in `hos_survivors_pad` before `survivors_ui_pad` takes R from the game) makes it turn the camera instead, and the aim is the automatic one while R is held. The third-person view is unchanged. Log `survivors: the right stick aims` (once) |
| Actor keeper: one census, one remove, lives and caps; the freeze watch | First version built and played 2026-12-04: **many bugs** (the user). Its log showed two causes. (1) Link's own item pool: the map makes 20 bombs, 20 seeds, a boomerang, a Din's Fire field and about 35 other items for him, all in the slots before his, which the old walk never saw. The keeper took them for ours: removed the seeds and bombs (the game made them again, about 40 actors every 10 s), and with 23 bombs counted the bomb cap was always full, so bombs stopped being thrown. (2) Its reads checked memory with VirtualQuery: a census took 20 to 60 ms of Link's update every 100 ms (the frame rate fell to 36-49, 1% lows of 7.7 fps); its heap scan found only non-actors (`AngleXZ`, `layerPos`) and started walks from them. Second version (built and played the same day): range checks only, no heap scan (`actor_scan` gone); an item-kind actor in the first census after a map load or a new run is the pool and is never counted, matched, returned or removed; the keeper looks after only what a launch took (`survivors_actors_own`) and the rupees; the caps count only ours. Its census took 70 to 160 us and bombs were thrown again, but **the level-ups never stopped** (the user): each rupee the cap removed was paid as XP (79 at a time: level 25 within a minute), and the rupees kept coming. Third version (built and played the same day): a rupee is ours only when our create made it (`survivors_actors_expect`, from `survivors_create_from`: the new rupee of that name a census finds within 2.5 m and 10 s of the create: enemy drops and pot loot); the lives and the cap touch only ours; a removed rupee pays no XP (`survivors_xp_credit` gone); a new rupee where a removed one was is logged (`rupee made again`, a count on the census line). No more level flood, but **rupees still filled the level** (the user, screenshot: clusters of green rupees): 403 rupees, 289 of them ours, 1503 removed in 10 s. The cause was older than the keeper: `survivors_xp.c` drops one rupee per enemy death, a dead enemy's record stays in `sv_foes` until its slot is used again, and the drop list held only 128 deaths for 30 s, so every old death dropped again each 30 s, and past 128 deaths 8 a tick without end. Fourth version (2026-12-05, compiled, not yet built or played): the drop is marked on the enemy's own record (`SvFoe` `dropped`), once a death; a record cleared for a new life or a new actor drops again only when that one dies. Din's Fire: the field's ELink asset `DinFire` plays on the action ShootableState = Prepare; our field started in Stationary and went to Sleep, never Prepare; the launch now sets Prepare (`notes/ghidra/elink-effects.md`). Each census line is now followed by the most common enemy and other names (a desert run's census held 231 enemies at 2:20 in wave 3, Big Leevers, while the waves counted 5 to 17 alive: open). Why the keeper: a Lost Woods run froze at 7:34 with no crash; the level filled with rupees, bombs were often never lit, boomerangs and seeds were left behind, Din's Fire's field was never removed. Lives (the keeper's clock stops while the cards show): our bomb gets its backup hit at 10 s and goes at 13 s; our Din's Fire field goes at 4 s; our seed or boomerang no launch holds at 6 s, any at 15 s; our rupees past `rupee_life` (60 s) and the farthest of ours past `rupee_max` (40) go, never one within pickup reach. Caps on our weapons out at once: 10 bombs, 10 seeds, 6 boomerangs, 2 fire fields. The Din's Fire effect call (an ELink emit from Link's thread, handle -1) is gone (the flame: Prepare, above). The freeze watch (`hos_freeze.c`, `HOS_FREEZE_S`): no frame for 10 s logs every thread's stack, the kernel's waits and the game threads' last calls. Logs: `survivors: actors:` every 10 s (counts by kind with ours, the pool, removals by kind), `a census from Link's slot` (with the pool's size), `asked to go`, `would not go`, `FREEZE:` |
| Right stick turns the camera; R3 third-person view | Written 2026-12-04, compiled (fast check), not yet built or played. (Since the row above, only with R held.) Top-down: the right stick's x turns the view at `camera_turn` (150) degrees a second (dead zone 7000). The game camera's held yaw (`hos_survivors_camera`) turns by the same angle, so the game's own left-stick movement still matches the screen (a yaw +d turns the facing +d: verified from the boomerang throw log, `notes\ghidra\camera-view-render.md`). The aim is the nearest enemy on screen, else the mouse. R3 (never given to the game in the arena) switches to the third-person view: no top-down matrix, no roof cut, the game's camera free (right stick and mouse), `topdown_face` = the game camera's level facing each frame (the slide and the aim use it). The run goes on (enemies, XP, items, chests, HUD). Link faces the nearest enemy in reach only while an auto-attack swing is pressed or under way (`survivors_foe_way`); otherwise he moves as in the game. Each switch takes the held yaw and the top-down heading again from the game camera (`survivors_view_gen`), and drops the mouse motion piled up in the top-down view. The cursor and the mouse-as-stick go by `hos_survivors_topdown` (`display.c`, `nn_hid.c`). Log `survivors: view third person` / `top-down`. Not known: whether boomerangs thrown in third person (no camera turn, 0.6 s wait, then the aim hook) fly the right way |
| Controls: move, aim, roll, interact. The game rolls on its own A while Link moves; its B does not roll. So interact (the game's A, E by default) never reaches the game: chests, the hub's warp portal (replaces the gossip stone, 2026-12-06; not built or played) and the cards read the host's own press (a character to talk to would need the game's action: not there yet); E also confirms the Character and Level Select. Roll (the game's B, and the Space key read by itself) gives the game A with the stick held (standing: the way he last moved). X (jump) is blocked. Which pad button is A or B is the Controls page's (`survivors_ui_interact`, logs `survivors: ui: interact pressed`, `roll pressed`) | Written 2026-12-03; A passed as it was rolled in play; A with the stick centred stopped Link |
| Auto-attack only with an enemy in reach; roll cancels it; no slow-down from swings | Written 2026-12-04, not yet built or played. The auto-attack swings only with a live enemy within the blade's reach + 0.75 m (`survivors_foe_in_reach`). No roll during an attack, no attack during a roll (the user): a roll pressed before the attack has begun (Y pressed, Link not yet in an attack state) cancels it and opens a 0.7 s window (`survivors_roll_window`): no Y, no auto-attack, no centred stick, no aim strafe or host slide. A roll press during an attack (changed 2026-12-08 at the user's request, compiled, not yet built or played): no queue. If the slash has not hit an enemy yet (`survivors_swing_landed`), it is cancelled: the host deals no more hits from it, nor from a slash that begins while the roll waits (`survivors_swing_cancelled`). After a hit, the hit stands. Either way the host taps the game's A (50 ms down, 34 ms up) from the press until Link is `Rolling`, at most 0.7 s, so he rolls at the first moment the game lets him: the logs show `CutS1 -> Rolling` on some presses and `CutS1 -> Move` with no roll on others, as the game rolls on A going down only. A press while a roll still waits takes no second charge. Instant cancel (2026-12-08, compiled, not yet built or played; needs the game's code rebuilt, as `nx2/oot_patches.py` changed): the game's own roll test runs in a slash only when the slash's cancel flags allow it, and only with the stick within an angle of Link's facing (Ghidra, notes/ghidra/link-sword-attack.md). So a head hook on the player's next-verb function (`main+0x7fb090`, `hos_sv_next_verb`) answers 99 (Rolling) while a roll waits and Link is in a `CutS` or `Charge` state, with Link first turned to the left stick; the basic attack's selector then cancels into the roll. Log `roll cancel: next verb 99 given in a slash, N ms after it began`. Logs `roll pressed, N ms after the slash began` (with `in an attack before its hit: the attack is cancelled` or `in an attack after its hit`), `rolling, N ms after the press`, `no roll: the game did not roll within 700 ms of the press`. `oot_survivors_slide` tops his speed up during the swing and 0.6 s after it, to a peak of his own speed (running and strafing apart; log `survivors: move speed`). Logs `roll pressed, ignored (no roll ready)` |
| Block with the shield (ZL, the mouse's right button) | Played 2026-12-05 (user): the shield comes up, no auto-attack while it is held, the right stick turns Link and the shield (`survivors_move.c` block aim), third person (right stick click) is the game's own ZL again. ZL passes in the arena (`survivors_ui_pad`); `survivors_blocking` is 1 while it is held, top-down only. The strafe's own lock-on is off (`hos_oot_strafe_yes`). The lock-on's marker, glow and dark screen edges: 10 renderer programs left out in the top-down view (`vk_draw.cpp`, `survivors_lockon_hidden`; built and played 2026-12-05: gone while ZL is held, a flash at the release while the rule was "ZL held" only, so now the whole top-down view; how they were found: `triforceVR\notes\ghidra\link-strafe-lockon.md`); no flash since (user, 2026-12-05). Did not help, still in: `hos_sv_block_camera` (ini `block_camera`), `hos_sv_block_lockon` (ini `block_lockon=0`: on, it takes the shield away). The lock-on and Navi sounds at a ZL press (user, 2026-12-07): the log's `survivors: sound KEY from ...` lines name each xlink key played in the 2 s after ZL goes down in the top-down arena; keys put in the ini's `mute_sounds=` are not played there (`survivors_combat.c` `sv_sound`, on the `searchAndEmit` trace head). Also the mixer: sounds of the classes in the ini's `mute_classes=` (default `target,navi_voice,navi_sound`: `SE_Navi_Lock*`, Navi's calls, her `SE_Navi_*` sounds; `host/audio_source.h`) are played silent in the top-down arena (`host/nn_audio.c` `render_voice`, `survivors_sound_muted`); the classes are read at the start now also without the pad speaker. Written 2026-12-07, not yet built; the keys are not yet known |
| Attack with RT (ZR) held | Played 2026-12-05: works. Link moved slower during swings, and the old move (a ChangePosition teleport each frame) made him jitter and once fall through the floor. Now `oot_survivors_slide` writes his controller's move direction and speed (as his walk does, `notes/ghidra/physics.md`), so the physics step moves him with the ground and walls: not yet played. ZR is still kept from the game in the arena; `survivors_attack_held` is 1 while it is held, top-down only (`survivors_ui_pad`). The auto-attack (`survivors_camera.c`) then swings every `attack_ms` with no enemy in reach too; the right stick's aim sets the way as before. Without RT it swings only with an enemy in reach, as before |
| Host swing (`attack_style=1`): Link's sword arm posed by hand, legs keep walking | Works, but the animation looks bad |
| The game's own slash (`attack_style=0`, now the setting) | Built 2026-12-03, not yet played. Y pressed, `CutS` state; no drawn sword. `oot_survivors_slide` adds what the game's movement lacks from the press to 250 ms after the slash. `hos_sv_blur` (around `f_804da430`) multiplies the game trail's length by `swing_scale`; `survivors_slash_tick` makes the hits' reach hand + trail. The real blade's own game damage is left unscaled, once a slash. Log `survivors: slash:` |
| Hits: enemies in the swing's area take damage, once a swing | Done. All spawned kinds hit (Stalchild, Leever, Deku Baba, Gohma Larva, Stalfos) |
| Health system: `life_scale`, varied damage | Done (2026-12-01). The game keeps the scaled life |
| Big sword overlay with trail | Done (2026-12-01). Looks like the Master Sword |
| Health bars, damage numbers, hit flashes | Done (2026-12-01). Seen by the user in play |
| Game's sword trail (`Blur_Default` emit) | Code in place; not verified that it shows |
| Rupee drops, XP bar, levels | Done 2026-12-01. The user saw rupees drop and the XP bar fill and start again at a level up |
| Rupee magnet (`pickup_range`) | Done 2026-12-01. Seen by the user. See "Experience" below |
| Tutorial (first visit, and from the gossip stone) | Written 2026-12-20, compiled (fast check), not yet built or played. See "Tutorial" |
| See-through cut (`see_through`) | Circle version with the walk test built 2026-12-20; not yet played. See "See-through cut" |
| Bigger rupees (`rupee_scale`) | Fifth try (root local scale each tick, and the world matrices of still rupees) built and played 2026-12-10: the user, "working" |
| Level-up cards, upgrades, auto items | Built 2026-12-01; not yet played. See "Level up" below |
| No "You got ..." box on pickups | Done 2026-12-03, seen by the user: the 12 pickups' Bools in `IsGet` and in its twin struct `0x41f3e410` on in all 6 level saves (`triforce-tools\survivors_isget.py`, see "Menus and level saves"). No code. `IsGet` alone did not stop the box |
| Game HUD and buttons cut down (`survivors_ui.c`) | Written 2026-12-02, not yet built or played. Hearts hidden too (2026-12-03, `Pa_HeartGauge_00`; shown again 2026-12-04: they are the player's health), and the item pages' R guide (`N_Shortcut_00`, `T_ShortCut_00`, `P_PageIcon_0*`); item buttons, D-pad guide, minimap, `NumDisplay_00` (rupees over Link: a guess) hidden; Y, ZL, ZR, L, R, D-pad blocked; A, B, X pass. Log `survivors: ui:` names each layout seen in the arena and PlayerStatus_00's panes, to find what still shows 2026-12-03: `PlayerStatus3D_00` (the rupee total over Link at a pickup, also the dive gauge) added to the hidden layouts; not yet built |
| The game's rupee and Skulltula counts at a pickup hidden; our token count shown | 2026-12-08: `PickUpWin_00` (the layout the log names at a pickup) hidden in the arena; the user saw no rupee or Skulltula count (build 11:36). Then: at each rise of the Survivors token count in a level, the Skulltula sign and the count show at the top right for 2.5 s (`sv_token_pop` in `survivors_hud.c`, `draw_survivors_token_pop` in `vk_menu.cpp`, `MKWVK_API_VERSION` 38). The user saw it show correctly at a pickup (build 11:54) |

### Experience

- Module `host/survivors_xp.c`, called once a frame from Link's update (`survivors_xp_tick`, after `oot_spawn_test` in
  `hos_main.c`).
- Drops: each frame it looks in `sv_foes` for a dead enemy it has not dropped for yet. It spawns a game rupee 0.5 m
  over the death position, with `survivors_create` (the game's create call, moved out of `oot_spawn_test` into
  `survivors_spawn.c` so both use it). The colour comes from the enemy's base life (`max_life / life_scale`): under 6
  `Obj_Rupee_Green`, under 12 `Obj_Rupee_Blue`, else `Obj_Rupee_Red`. So Stalchild, Leever, Deku Baba, Gohma Larva give
  green; Peahat blue; Stalfos and ReDead red. The actor names come from the game's file loads (`Pack/Actor/Obj_Rupee_Green.pack.zs`).
  Log: `survivors: drop:`.
- Colour up by the run clock (2026-12-09, compiled, not yet built or played): most drops stay green. From
  `rupee_up_from` (60 s) a drop may come one colour up (blue, 5) with a chance rising to `rupee_blue_top` (8 %) at
  `rupee_blue_by` (300 s), or two up (red, 20) with a chance rising to `rupee_red_top` (2 %) at `rupee_red_by` (480 s).
  A green-base kill gives on average 1 XP before 1:00 and 1.7 XP from 8:00. Why: the rule before made every drop red
  (20 XP) from 8:00: Lost Woods log of 2026-12-09 had level 19 at 5:00 and level 75 at 10:00, every card used up.
  Changed 2026-12-10, see "XP balance" below: blue top 50 %, red top 4 %, on the wave-table clock.
- XP: the rise of the wallet, game data Int `PlayerStatus.CurrentRupee` (hash `0xa77921d7`), while in the arena. So the
  game's own pick-up does the work, and a rupee's value is its XP (green 1, blue 5, red 20). The wallet's value at the
  start of the run is not counted. At `xp_wallet_reset` (50) the wallet is set to 0 through the game's SetInt, so a
  child's 99-rupee wallet never fills. New helpers in `hos_main.c`: `oot_gamedata_int`, `oot_gamedata_set_int`.
- Levels: level 1 to 2 takes `xp_level_base` (4) XP, each next level `xp_level_step` (1) more (5 and 5 before 2026-12-08,
  4 and 3 before 2026-12-10). A Heroic run multiplies each level's need by `xp_scale_heroic` (1.5), a Master run by
  `xp_scale_master` (1.45), rounded. Each level up adds 1 to
  `survivors_level_ups` (for item 2 to spend) and logs `survivors: xp: level`. A run's XP and level start again when
  Link leaves Hyrule Field.
- XP balance (2026-12-10, compiled, not yet built or played). Goal (the user): level 50 at the end of a Normal run
  (10 min), 60 at the end of Heroic (15 min), 75 at the end of Master (20 min).
  - Measured, Lost Woods on Normal, from the XP lines placed on the wave clock by line number:
    `triforce-work/logs/triforce_log_round5_user.txt` (blue top 8 %, red top 2 %, step 3) and
    `triforce_log_hand2_crashfix.txt` (the rule before: blue 100 % from 2:30, red 100 % at 8:00, step 3).
    XP by minute 1-10: 20 40 56 64 104 187 207 246 319 ~345 (level 15) and 30 61 172 268 436 671 977 2017 4975 8413
    (level 75). Rupees uncollected stay few (the 10 s actor census: at most 3 and 12 of ours lie in the level), so XP
    collected is about XP dropped. Drop colours past the first 40 drops are not in these logs (the drop line stops at 40).
  - Kills a minute (XP of the minute over the mean XP a drop under that run's rule): both runs about 20 a minute from
    0 to 7 min (the user's 20 19 13 6 27 53 12, the other 21 10 22 12 16 18 19). From 7 min they part with the player's
    level: the user's run (level 12-15) 23 43 15; the other (level 25-75) 56 148 172.
  - Model (scratch script, not in the repository): kills a minute as above, from 7 min a straight line in the level
    between the two runs' points. It gives back the two logs: 3 5 6 7 8 10 11 12 14 15 against 3 5 6 6 8 11 11 12 14 15,
    and 4 7 10 12 17 25 28 38 58 74 against 4 6 10 13 16 21 25 36 57 75.
  - Fit: `xp_level_step` 3 -> 1, `rupee_blue_top` 0.08 -> 0.5, `rupee_red_top` 0.02 -> 0.04, ramps unchanged
    (60 s, blue by 300 s, red by 480 s). The colour ramps now run on the wave-table clock (run seconds over the clock
    stretch: Heroic 1.5, Master 2), so the colours follow the waves on each run length.
  - Heroic and Master are not measured: no log of either. The model takes kills a minute at real time t as the count
    factor (1.25, 1.5) times Normal's at wave-table time t / stretch, as the spawn gap is in real seconds and group and
    most are times the count (`survivors_waves.c`). Enemy health (x1.75, x3) is not in it.
  - Level at the end of each minute (old: the settings before; Normal old from the log, the rest from the model):

    | run | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 | 16 | 17 | 18 | 19 | 20 |
    |---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
    | Normal old (log) | 3 | 5 | 6 | 6 | 8 | 11 | 11 | 12 | 14 | 15 | | | | | | | | | | |
    | Normal new | 4 | 7 | 10 | 11 | 16 | 21 | 24 | 30 | 41 | 50 | | | | | | | | | | |
    | Heroic old | 4 | 5 | 7 | 8 | 9 | 9 | 11 | 13 | 14 | 15 | 16 | 17 | 20 | 22 | 23 | | | | | |
    | Heroic new | 4 | 6 | 8 | 10 | 12 | 13 | 16 | 20 | 24 | 26 | 29 | 34 | 43 | 52 | 59 | | | | | |
    | Master old | 4 | 6 | 7 | 9 | 10 | 11 | 12 | 12 | 14 | 15 | 17 | 19 | 19 | 20 | 22 | 23 | 26 | 29 | 30 | 32 |
    | Master new | 4 | 7 | 8 | 10 | 13 | 15 | 16 | 17 | 20 | 23 | 28 | 32 | 34 | 35 | 40 | 45 | 56 | 65 | 74 | 75 |

  - Tuning: too slow or fast on one run length: `xp_scale_heroic` / `xp_scale_master` (higher: slower). The early
    minutes: `rupee_blue_top`. The last minutes: `rupee_red_top`.
  - New log once a minute: `survivors: drops: minute M-M+1: green G, blue B, red R` (the drops' colours, every drop).
- Screen: an XP bar at the top centre, green, with "LV" and the level beside it; the bar flashes for 0.8 s at a level
  up. Fields `xp_on`, `xp_level`, `xp_fill`, `xp_flash` at the end of `MkwVkSurvivors`; drawn by `draw_survivors_xp` in
  `vk_menu.cpp`. `MKWVK_API_VERSION` stays 26 (no new function).
- Seen by the user (2026-12-01): the rupees drop, the pick-up fills the XP bar, the bar starts again at a level up.
  Not checked yet: whether the game also drops its own items on these deaths.
- Magnet: every 0.25 s `sv_rupees_find` walks Link's actor list (`[link+0x1b0]`, one entry each 0x60 bytes, the actor
  at `+0x40`, as `vr_body.c` in `triforceVR` walks it) for actors named `Obj_Rupee_*` with the actor vtable
  `0x84b45e18`. Verified 2026-12-01: up to 12 rupees found among about 550 actors.
- First try (2026-12-01): writing the rupee's position (`+0x31c`) each frame. It did not move (the user saw it); the
  log showed the game put it back 0.4 to 0.8 m each frame. The rupee's physics body sets its position.
- Now: each frame a rupee within `pickup_range` (5 m, flat distance) starts to fly. Its Havok body is given a speed
  toward Link's feet + 0.5 m, `pickup_speed` (8 m/s), 4 times that after 1 s, never past him in one frame. The body
  is found as `vr_physics.c` (in `triforceVR`) finds it: rigid body `rb = [[[[actor+0x270]+0x50]+0x20]+400]`, body
  id `[[rb+0x78]+8]`; world 1 from the chain at `main+0x4c7df00` (checked by the hknpWorld vtable at
  `[main+0x4ca1b70]+0x10`, and that the world's record for the id names that rb); the speed set with the game's
  `main+0x17b0c20` (world, handle, float4 speed), from Link's update. The handle is the body record's `+0xB0`
  (`0x8000000000000000` with the record's id `+0x58`), not the 32-bit id: the first build passed the id and the game
  crashed in that call (2026-12-01 10:40, read of guest `0x1010`). Logs: `survivors: magnet: rupee ...: body found /
  NOT found ... world ... holds it / does NOT hold it`, and `a flying rupee is gone N s after it set off` (picked up).
- Verified 2026-12-01: the user saw the rupees fly to Link; the log shows each one gone about 1 s after it set off,
  and the XP rising (level 7 in one run). The rupee bodies are in world 1. No crash from the set-speed call from Link's
  update in that run.
- Seen: the rupees are hard to see on the green field. The user wants them 2 times bigger, no outline.
  - First try (2026-12-01): scale 2,2,2 in the create parameters (`+0x30`). The user saw no change: the create call
    ignores it for rupees. `survivors_create` still takes a size; the rupee drops pass 1.
  - A coloured outline drawn on the overlay round each rupee was tried and removed: the user did not want it.
  - Second try, built, not yet played: each frame, from the magnet tick, each rupee's model (`f_80994de0`(actor)),
    its first part's instance (`[[[model+0x28]]]`), the skeleton (`instance+0xf8`), the root bone's local record
    (`[skeleton+0x18]`, 0x60 bytes): scale `+0x10` set to `rupee_scale` (2), flag bits `0x03000000` ("scale 1",
    `link-skeleton-equipment.md`) cleared. Log `survivors: size:` gives the flags and scale before the first write and
    a frame after two writes.
  - Result (2026-12-01): the write stays (scale 2 a frame later), but the user saw the same size. The root bone's
    flags were `0x0F000000`: `0x0C000000` is "identity, copy the parent", so its scale is not used.
  - Third try, built, not yet played: all four flag bits cleared, the local matrix (`+0x20`, 4 columns of float4) set to
    identity, scale 2. The log now gives the local matrix before the first write and the root's world matrix column
    lengths (`[skeleton+0x20]`, bone 0) a frame after: 2 there means the world got the size.
  - Result (2026-12-01): flags 0 and scale 2 stay, but the root's world matrix keeps column lengths 1. The world
    matrices are not made again from the locals (guess: a rupee has no bone animation, so they are made once).
  - Fourth try, built when the lock is free: the locals are left alone; each frame every bone's world matrix
    (`[skeleton+0x20]`, 0x40 each, count from the skeleton resource `+0x38`) gets its 3 columns scaled to length
    `rupee_scale` (skipped when already there) and its place moved out from the root's by the same factor. Log: bone
    count, root world column lengths and place, and the actor's place, before and a frame after. If the size shows
    in the log but not on screen, the GPU's copy (`[skeleton+0x38]`) is not made again either.
  - User, 2026-12-02: the rupees do show bigger, but only within a certain distance of Link (not known yet: whether that
    distance is the magnet's `pickup_range`, the actor-list search radius, or the model's level of detail). The same
    world-matrix scaling is the plan for giant enemies (boss stand-ins); animated enemies rebuild their world matrices
    each frame, so it would have to be written after the game's bone pass.
  - User, 2026-12-10: the rupees are small near Link and sometimes bigger far away. Cause, from the logs
    (`triforce-work\logs\round2_triforce_log.txt` and the others: 378 checks at length 1.00, 1589 at 2.00 a frame after
    a write): the game makes a **moving** rupee's world matrices again each frame, after our write from Link's update.
    The magnet moves the rupees near Link, so those are back at 1. Rupees that lie still keep our write. The game's root
    world matrix is base x local matrix, then times the local scale `+0x10`, unless flag bits `0x3000000` are both set
    (`triforceVR\build\ghidra\decomp_bones2.c:118-130`); children take the parent's scale unless their flag bit 23 is
    set. Notes: `notes/ghidra/actor-spawn.md` "Rupee size: small near Link, big far away".
  - Fifth try (`sv_rupee_size`), built and played 2026-12-10, the user: "working". Each tick, for every rupee: flag
    bit `0x2000000` of the root's local record cleared and its scale `+0x10..+0x18` set to `rupee_scale`, so each rebuild
    by the game is big; the world matrices still scaled for rupees that lie still. Log: one `survivors: size: <kind>:`
    line per rupee kind, the scale written and read back a tick later, the root world column lengths, bone 1's flags.
- The magnet holds while the level-up cards show (`survivors_held`): no speed set, the flight's clock paused.
- Helpers for other features (in `survivors.h`): `survivors_actors_named` (actors in Link's list by name prefix, within a
  radius) and `survivors_body_velocity` (an actor's Havok body speed). Asked for by the level-up session for bombs.

### Level up

- Module `host/survivors_levelup.c`. Called once a frame from Link's update (`survivors_levelup_tick`, after
  `survivors_xp_tick` in `hos_main.c`), from the pad read (`survivors_levelup_pad`, first line of `hos_survivors_pad` in
  `survivors_move.c`), from each enemy's damage update (`sv_items_hit` in `survivors_combat.c` calls
  `survivors_weapons_hit`), and from the HUD (`survivors_levelup_hud` in `survivors_hud_tick`).
- **Weapons have no levels. A weapon card gives the weapon once; after that only stat cards (Count, Damage, Size, Speed,
  Time, Pierce) change it.** (2026-12-10: the old 5-level tables, `text[]` and `lv[]` per weapon, are gone from `ups[]`;
  each weapon has one `text`, its `base` numbers and `count_max`, the most Count cards. `levelup_start` takes a weapon by
  name only.) Link's own level (XP) is not a weapon level and stays.
- When `survivors_level_ups` is above 0, the screen shows `levelup_choices` (4) cards, picked at random from the
  weapons not yet owned, the stat cards of owned weapons, and the upgrades not yet at their most takes. The game does not pause: the left stick still moves Link. D-pad or right stick moves the
  choice, A takes it (input waits 0.4 s after the cards open). While the cards show, A, the D-pad and the right stick do
  not reach the game. One card taken takes 1 off `survivors_level_ups`; more level ups open new cards at once.
- Why no pause: the game's pause menu stops Link's update, and `hos_survivors_arena` turns off 0.3 s later, so the pad
  hook stops too and the cards could not be closed. A real pause needs research (an arena flag that stays on while the
  game is paused, or a way to stop actors' updates).
- Upgrades (each up to 5 takes, `STAT_TAKES`, or its `max`). Stat upgrades change `scfg` each frame from the settings file's values
  (`survivors_cfg_base` in `survivors_config.c`), so an edit of the file does not lose them, and they do not add up twice:
  - Sword Damage: `swing_damage` +20% a card. Sword Reach: `swing_scale` +10% a card (blade, trail and hit reach).
    Sword Speed: `attack_ms` x0.9 and `swing_ms` x0.93 a card. Magnet: `pickup_range` +30% a card.
  - Power: item damage +15% a card. Quick Hands: item cooldowns x0.92 a card.
- Weapons (no levels: each weapon's numbers are its `base` in `ups[]`, changed only by its stat cards). All are the host's own: not game actors, drawn
  on the overlay, their hits through the same game damage queue as the sword (`survivors_deal`), so damage numbers,
  health bars and deaths (and rupee drops) work the same:
  - Bombs: thrown at a random enemy within 8 m (else a random spot 3 to 6 m away), fly 0.5 s, blow up at 1.3 s, hurt for
    0.15 s within the blast.
  - Boomerang: flies at the nearest enemy (else Link's facing) to its range, then back to Link at 1.2 times the speed;
    hits each enemy once on the way out and once on the way back.
  - Slingshot: seeds at the nearest enemy in range, 20 m/s; a seed stops at its first hit. No enemy in range: no shot.
  - Din's Fire: a ring grows from Link to its radius in 0.5 s and hits each enemy in it once.
  - Din's Fire in two parts (2026-12-09, compiled, not played; the user): the game's field hurts with its own ring, so its
    size is the game's. Without the card Din's Second Wave (`dinwave`, max 1, offered once Din's Fire is held) the keeper
    removes the field at `din_first_s` (0.75 s; it grows over 3 x 30 frames, 1.5 s at 60 fps), so its ring stops at about
    half. With the card it lives 4 s and grows to its full ring. Not known: whether the flame's picture stops with the
    actor, and how far the ring has grown at 0.75 s (tune `din_first_s`).
  - 2026-12-10 (compiled, not played; the user: "dins fire effect still plays the full effect not just half"): without
    Din's Second Wave the field is made at half size (`DIN_FIRST_SIZE` 0.5, the create's scale, `survivors_levelup.c`), and
    `din_first_s` is 4 by default (the full life), so the half-size field grows its whole ring. Log `survivors: weapon:
    ExpandFireField at ..., size 0.50`. Not known: whether the game's flame effect follows the actor's scale.
  - 2026-12-10, round 2 (compiled, not played; the user: "dins fire not fixed"). Evidence: in the log of that test, 15
    fields were made and only 1 was asked to go; the census said `fire 4 (1 ours)`. The keeper removes only fields it
    owns, and a launch claimed its field once, when found; a claim fails while the actor's slot does not name it back
    (`ak_where`). So the field was never removed and grew its whole ring. Now the launch claims its field every frame
    while it waits (log `claim of ... failed` when one fails). The field's AI (`ExpandFireField.root.ainb`, its
    `DinFireParam`): the ring grows to 3 m in 20 frames, stays 30 frames, then grows by 4 m in 20 frames, so
    `din_first_s` is 0.8 again (the removal comes before the second growth at 0.83 s). Not known: whether the flame
    effect stops with the actor.
  - Round 4 (2026-12-10, `triforce_log_round4b_user.txt`): the field went to Sleep at 0.81 s (`set to 0 ... now 0`,
    probes `shoot state 0`), and the flame stayed big. The AI only changes the hit sphere; the flame is the effect
    `Ply_Magic_DinFire_05` (light versions `_06`, `_07`) that the effect list (`ELink2/elink2.Product.110.belnk.zs`, user
    `ExpandFireField`) plays with no Scale (1.0). `survivors_din_elink` (`survivors_levelup.c`, called from
    `survivors_unpacked`) adds Scale `din_scale` (0.5) to the `_05` and `_06` asset blocks as the list is decoded; `_07`
    then plays `_06` (the room for the added value). Asset parameter bit 13 is Scale: the list's parameter names
    (4 user, 58 asset) put `Scale` 14th of the asset ones; the value is an index into the list's direct value table
    (`+0x20` + 8 x (`+0x28` + `+0x2c`), 0.5 is index 17). Tested on the file outside the game, not in the game.
  - The Deku Shield burns away near the field (the user). Fire Keese and other fire must still burn it, and the field
    must still light grass and bombs (the user, 2026-12-10). Packs: grass's ChemicalParam has `IsOffensiveFired` true, the
    shield's (`Weapon_Chemical_WoodShield`) false; the field's attack (`AttackParam/ExpandFireField`, fire damage element)
    uses SensorHitParam `ExplosionActorCommon` with `IsThroughSameAffiliation` false. Not proven which path burns the
    shield. Tried 2026-12-10: `IsThroughSameAffiliation` true in the Din's Fire pack only (`triforce-work/logs/din_test_run1.txt`).
    Link was hurt 6 times, but the run also threw bombs (`levelup_start=din,bombs`), and the user says the bombs hurt him.
    The log does not show which hit him. Put back (`sv_din_pack_through`, `survivors_waves.c`; log `survivors: din: the
    Din's Fire field's attack passes Link's side`) and run again with Din's Fire only (`din_test_dinonly.txt`,
    `levelup_start=din`, 120 s): 15 casts, 0 bomb launches, Link not hurt, `Weapon_Shield_Deku actors 2` at all 60
    checks. Not proven: that this change is what keeps the shield, and that grass and bombs still burn.
  - Flame size, played 2026-12-10 (`din_test_run1.txt`, shots `triforce-work/din_shots_run1`): the log has
    `Scale set to 0.500 (value table 17)`; the flame is a small ball at 30 frames after a cast, a faint ring at 60, gone
    at 90.
  - 2026-12-10, the user: "still not seeing dins fire animation getting cut short". `survivors_din_elink` now also sets
    the effects' `Duration` (asset param bit 7, define 11) to `din_first_s` x 60 frames, the nearest value in the
    effect list's value table (0.8 s: 48). The game uses `Duration` on other effects with values like 30, 100 and 460
    (`Dummy_Onetime` 30). Not verified: that it counts frames and that it ends the picture. The effect list is decoded
    once, so with Din's Second Wave the picture also ends at `din_first_s`.
    Played 2026-12-10 (`triforce-work/logs/din_test_duration.txt`, shots `triforce-work/din_shots_duration`): the log has
    `Duration 48 frames (value table 369, din_first_s 0.80)`, but `cast2_+60f.png` shows the same full ring as
    `din_shots_dinonly/cast2_+60f.png` without Duration, and the ring is gone by +90f in both. Duration does not cut
    this effect short; the Duration code is taken out. The stop now (not played yet): `nx2/oot_patches.py` hooks f_8012dae0 (an ELink
    asset's effect start, x0 its executor); `hos_sv_fx_exec` keeps each executor whose entry is `ExpandFireField`'s
    `通常版`, `軽量版` or `超軽量版` (`Ply_Magic_DinFire_05`, `_06`, `_07`; not the key `DinFire`, probe log din_test_fxprobe). At `din_first_s`
    the executor's event (+0x18) is found in the event pools (main+0x4c7e260 bases, +0x4c7e268 strides) and stopped
    with f_807ec120, the call the spin effect's stop uses. Log: `survivors: weapon: Din's Fire flame ... stopped`.
    The event and its serial are read when the effect starts: the game reuses the executor for later effects, so
    read at 0.8 s it names another effect (din_test_fxstop2: 35 of 40 not in the list). Played 2026-12-10
    (din_test_fxstop3, 12 casts): 9 stopped at 0.80-0.82 s, 3 "event already ended" (not seen on screen); the
    screenshots of casts 1-3 show the ring at +30 frames and no flame at +60 and +90.
- Damage of an item hit: its damage (`base`, with its Damage cards) x Power, 15% up or down. The run's upgrades start again when Link leaves
  Hyrule Field, as XP does.
- **Four more weapons (2026-12-06, written, not built, not run):** Megaton Hammer, Deku Nuts, Light Arrows and Nayru's
  Love. Each is a row in `ups[]` (`survivors_levelup.c`) with a perk, so the cards offer it only after the sage's one-rank
  card is bought: Darunia, Saria, Rauru and Ruto. Their code is `host/survivors_relics.c`. They are host effects: no game
  actor is made. A hit goes through `survivors_deal_later`, as the Deku Stick and the seeds do, so damage numbers, Power,
  Item Damage, critical hits and deaths work. The timer is the other weapons' (`lv_next`), and it holds while
  `survivors_held` is 1. The level numbers are the `ups[]` rows.
  - Megaton Hammer: every enemy within the radius takes one hit. The ring is the spin attack's.
  - Deku Nuts: the same, small damage, and each enemy is stunned (`survivors_stun`, the `PERK_STUN` mechanism).
  - Light Arrows: a shot from Link at the nearest enemy within 14 m; every enemy within 0.7 m of its line, up to 14 m,
    takes one hit. More arrows go at the next nearest enemies. No enemy in range: no shot, and the cooldown does not start.
  - Nayru's Love: a shield, not immunity. A use gives a strength of 2, 3, 4, 6 or 8 quarter hearts for 10 to 12 s. When
    `life_tick` sees Link's life drop, `survivors_shield_back` says how much the shield puts back (the smaller of the drop and
    the strength left) and `survivors_shield_spent` takes it off. A drop past the strength costs Link the rest. The
    shield ends at strength 0 or when its time is up. A new use sets the strength to full. Its time holds while the cards or
    the pause menu show. It does not use `protect_until`; Hit Protection is as before.
  - The stun time of an enemy is a clock time: it runs on while `survivors_held` is 1.
  - On screen: the Hammer and the Nuts write the spin ring's fields when it is free or dimmer. The arrows and the Nayru ring
    are `relic_*` fields at the end of `MkwVkSurvivors`. `MKWVK_SURV_INV` is 16 (there are 16 weapons and upgrades).
  - Log: `survivors: weapon: Megaton Hammer ...`, `Deku Nuts`, `Light Arrows`, `Nayru's Love`.
- Screen: new fields at the end of `MkwVkSurvivors` (`lv_*` the cards, `fx[]` the items in flight with `MkwVkSurvivorsFx`,
  `inv[]` the owned upgrades, shown bottom left with their level). Drawn in `vk_menu.cpp` by `draw_survivors_fx`
  (before the sword), `draw_survivors_levelup` (last, over all), with the icons of `draw_sv_icon`. `MKWVK_API_VERSION` stays
  26 (no new function).
- Cooldown clock on the bottom-left items (written 2026-12-04, not yet built or played): `inv_wait[]` (end of
  `MkwVkSurvivors`) is each item's wait left over its whole, `lv_next / lv_whole`; `draw_survivors_levelup` shades that
  part of the icon (black, alpha 150): all shaded when the item fires, then uncovered clockwise from 12 o'clock, all clear
  again at its next use. A new level or Quick Hands rescales the wait left (`lv_cd`, the cooldown last seen), so the
  clock and the next use speed up together, without a jump. Upgrades that are not used (Power, Magnet...) stay clear.
- Look (2026-12-05, compiled, not yet built or played): `draw_survivors_levelup` uses the Level Select's game textures:
  `ui::system_bg` over the game, `ui::column_bg`, the header `ui::banner` with the title, cards as `draw_survivors_levels`
  draws them (brown picture area with the icon, text band, `kEdge` / `kGoldHi` edge, `ui::cursor` on the chosen one), the
  separator mark between the level and the text, `ui::prompt_bar` with the game's button icons. It takes the menu's
  `ui::Ctx` from `draw_overlays`. The whole popup fades in by its vertices' alpha.
- Rarity and stat cards (2026-12-07, written, not built or played): each card shown gets a rarity (`lv_rarity`):
  common, uncommon or rare, rolled by chance; the odds grow with Link's level (`lv_rarity_odds`, 2026-12-10, see
  [survivors-card-odds.md](survivors-card-odds.md) "Tier odds"). The tier sets the boost: 1x, 2x or 3x the card's
  step for a stat card. A new weapon's card has no rarity. A Count card is always Legendary (+1); a Pierce card, Heart
  Container, Roll Charges and Din's Second Wave are always +1.
- Card weights (2026-12-07, written, not built or played): each card has `weight` (1 to 100, 0 is 100), drawn by
  `lv_draw` for the level-up cards, a banish's new card and the sages' start buffs. The numbers and why:
  `docs/survivors-card-odds.md`.
  15 new stat cards are in-run versions of the Gold Skulltula and sage perks (Pegasus Step, Heart Container, Critical Hits,
  Executioner, Boss Slayer, Hit Protection, Stun, Quick Roll, Roll Speed, Roll Charges (2 takes), Token Hunter; Spin
  Cooldown and Spin Damage once Spin Attack is bought; Roll Damage and Roll Knockback once Roll Attack is bought). A stat card
  has `perk` and `each`: `survivors_perk` adds `survivors_run_perk` (this run's cards taken x `each`), so the shop's code applies
  it. Heart Container adds 4 quarters a card through `survivors_perks_add_life`. Card text for a stat card is `fmt` with `#`
  as `step` x the cards taken; a weapon card has its one `text`. Drawn by `draw_survivors_levelup`: the rarity
  name on top and the colour of the edge, level line and picture (grey, green, blue, orange); Uncommon and up have a glow
  round the card, Rare and up turning rays behind the icon, Legendary a shine across the card, rising sparkles and a ring
  when the cards open (`sv_rarity_glow`, `sv_rarity_rays`, `sv_rarity_shine`). The HUD's owned list wraps at 16, the pause
  menu's at 20 (`MKWVK_SURV_INV` 40, `MKWVK_API_VERSION` 33). Logs: `survivors: levelup: took <name> (<rarity>), <n> taken` and, for a weapon's stat card, `took <weapon>: <stat> (<rarity>), <n> of <most>`.
- Settings: `levelup` (1), `levelup_choices` (4), `levelup_start` (for tests: `levelup_start=bombs,din,damage:3` starts a
  run with Bombs, Din's Fire and 3 Sword Damage cards; a weapon takes no number, and `bombs:3` logs that the 3 is not used). Logs: `survivors: levelup:`, `survivors: weapon:`, `survivors: weapon hit:`.
- Played by the user (2026-12-01): the cards open, a pick applies, Bombs, Din's Fire and the Boomerang hit enemies (log
  `survivors: weapon hit:`). User's verdict: **the items and icons must be the game's own, not drawings**, and **the game
  must pause** while the cards show. Work on both started 2026-12-01 (next section).

#### Next: the game's own items, icons and a real pause (in progress)

- Item actors (the full list is the folders in `triforce-game\romfs\Pack\Actor`): `Obj_Bomb` (a bomb in the world),
  `Obj_Bombchu`, `Weapon_Boomerang`, `Weapon_Range_SlingShot`, `Obj_DekuSeed`, `Obj_DekuNut`, `Item_DinFire` and
  `Pouch_DinFire` (the pickup and the pouch entry; no separate Din's Fire effect actor), `PlayerShockWave` (not yet known
  what it is). `Item_*` are pickups, `Pouch_*` inventory entries.
- Icons: `romfs\UI\Tex\IconSh\Item_Bomb_Sh`, `Item_Boomerang_Sh`, `Item_DinFire_Sh`, `Weapon_Range_SlingShot_Sh`,
  `Weapon_Sword_*_Sh` (`.bntx.zs`). The renderer already loads game BNTX pictures (`gpu/vk/vk_imgui.cpp` `art_thread`,
  drawn with `ui::skin`).
- Pause plan (not run yet): while the cards show, `realtime_step` in `host/nn_vi.c` gives the game a near-zero time step
  (the hook at `nx2/oot_patches.py` ~333-345 scales the game clock `f_80706be0` and the global step at `0x84d61fc8`), so
  Link's update, the camera hook and the pad read keep running. Our own wall-time timers must hold too: auto-attack
  (`survivors_camera.c`), spawns (`survivors_spawn.c`), the slide (`survivors_move.c`), the magnet (`survivors_xp.c`).
- Not working: the game's pause menu (+) and the item wheel (L) stop Link's update, so `hos_survivors_arena` goes off.
- Done 2026-12-01, not built or played yet:
  - Icons: `gpu/vk/vk_imgui.cpp` `art_thread` loads the `IconSh` files above (log `vk: ui: survivors icon`);
    `vk_menu.cpp` `sv_icon_name` / `draw_sv_icon` draw them (sword icons for the 3 sword upgrades, the green rupee for
    Magnet; Power and Quick Hands keep drawings). The in-flight items still use the icon until real actors replace them.
  - 2026-12-06 (compiled, not yet built or played): Sword Damage shows the Master Sword, Sword Speed the Kokiri Sword,
    Quick Hands a drawn clock (gold rim, cream face; the user's choice over the Ocarina of Time icon), Power a drawn
    Triforce (top triangle bright). The game's files
    have no flat Triforce or clock picture: `UI/Tex/Icon` (129 icons) and the `Common` and `Title` layout textures have
    none (the logo's Triforce is under the Z); the quest items (medallions, Triforce) are 3D models only.
  - Pause: `survivors_held` (in `survivors_levelup.c`, 1 while the cards show) makes `realtime_step` (`host/nn_vi.c`)
    give `pause_step` seconds a frame, 0.00005 (1/20000) by default and at the least (28 pauses and level-ups at 1/20000 in `triforce_log_items_round2.txt` and `round3_triforce_log.txt`, no crash). A step of 0 (-0.0, tried 2026-12-10) crashed the game: after `pause: start` Link's controller read `ctrl dir nan nan speed nan`, and Havok stopped with svcBreak (lr 0x8505c03c) about 100 ms later (`triforce-work/logs/triforce_log_user_crash_cards.txt` lines 9050-9065). So enemies still move at 1/20000 speed while held; a full stop needs another way. While held, every
    enemy's body is held still (`hold_tick`) and life Link loses is put back (`life_tick`, log `perks: paused:`). The auto-attack (`survivors_camera.c`), spawns (`survivors_spawn.c`) and our items
    stop. Still to do: the slide (`survivors_move.c`) and the magnet (`survivors_xp.c`, ask the XP session).
- Real items, research done 2026-12-01 (packs read, nothing run):
  - Bombs: spawn **`Item_Bomb`** (the live bomb: AI `BombTimer`, `Bomb_Blink`, `DetonatePos`; ChemicalParam
    `AtkExplode`, `InitialDetonate`). `Obj_Bomb` is only the pick-up bomb, no explosion. Throw: speed through its physics
    body as the magnet does (`survivors_xp.c` `sv_body_in`, `SV_BODY_SET_VEL`). Unknown: does the fuse start at spawn.
  - Boomerang (`Weapon_Boomerang` needs its thrower), Slingshot (the seed `Shootable_DekuSeed` is made by the slingshot,
    no pack of its own) and Din's Fire (Link's own AI action `Player.action.usedinfire.module`, no effect actor): Link
    must use them. Pouch: `oot_pouch_change` (`hos_main.c:833`). Item button: ShortCut_00 vtable `+0x28` with 1, then
    `main+0x33f9820(screen, 0)` (verified, `notes/ghidra/hud-ui-screens.md:135-137`). Use: a pad press injected as
    `hos_survivors_pad` does for Y. Unknown: which button uses the item, whether Link stops, ammo and magic.
  - `PlayerShockWave`: a player attack sensor, probably the hammer's; not Din's Fire.
  - Next probe run: spawn `Item_Bomb` 3 m from Link and log for 6 s; put Boomerang, Slingshot, Din's Fire in the pouch,
    equip one, press R, ZR, then B, and log Link's state names.
- Done 2026-12-01 (second step, built, not yet played):
  - Bombs are the game's `Item_Bomb`, spawned 1 m over the target (no throw speed yet) by `survivors_levelup_tick`
    (log `survivors: weapon: Item_Bomb at ...: made`). Our own drawn bomb and its hit test are gone.
  - Game damage scaled: `sv_foe_update` (`survivors_combat.c`) sees an enemy's life drop that our own hits do not
    explain (`SvFoe.expect`), and queues `drop x (life_scale x Power - 1)` more through `survivors_deal`. So a bomb (or any
    game attack) does as much to a scaled enemy as to a normal one, times Power. Log `survivors: game damage:`.
  - Pause: the slide (`survivors_move.c`) holds too. The magnet hold is asked of the XP session.
- Left: Boomerang, Slingshot, Din's Fire used by Link through the item button (the probe above); a throw speed for the
  bombs; whether a bomb hurts Link.
- Played 2026-12-01 (user's screenshot): the `IconSh` icons drew as black shapes (they are the game's shadow icons);
  `Item_Bomb` spawns but lies unlit and never explodes; the cards should take the left stick. Game damage scaling works
  (log `survivors: game damage: Enemy_Stalfos_Weak lost 2, 38 more for the scale`).
- Fixed after: icons from `romfs\UI\Tex\Icon\<name>.bntx.zs` (the colour ones, same names without `_Sh`); the cards take
  the left stick or the D-pad (the left stick does not reach the game while they show).
- Bomb fuse: `Item_Bomb` uses the chemistry system (material `BombFruit`: `IsBurnedExplosion`, `IgnitionFrame`;
  ChemicalParam `InitialBurn`, `InitialDetonate`) and its AI `ExecuteBarrelBombAI` with `BombTimer`, `ShootableState`,
  blackboard bool `IsShooterChild`; ShootableParam `NoShooterCreateStartState`.
- Bomb fuse research (2026-12-01, Ghidra output `triforceVR\build\ghidra\bomb_*_2026-12-01.*`):
  - `NoShooterCreateStartState = 827433208` = Murmur3("Stationary") (computed): a bomb made with no shooter rests.
  - The shootable's state is the byte `+0xde` of each shootable object (read, `main+0x2ae3e30`); the enum values are not
    known. `InitialBurn` / `InitialDetonate` are bytes `+0x96` / `+0x97` of the chemical param object; Item_Bomb has
    both false (read).
  - `BombFruit`: `IsBurn`, `IgnitionFrame 0`, `IsBurnedExplosion`, `IsExplode` all set: any fire explodes it at once.
    `LifeParameters/BallBomb` `MaxLife 1` (a hit may blow it up: guess).
  - Try 1, in the code now, not yet run: `survivors_create_from(..., creator)` writes create param `+0x70` = Link's
    actor for the bombs (`survivors_levelup_tick`). Log `survivors: bomb: Item_Bomb has a damage update` says whether a
    bomb runs the damage update (for try 2: our own hit on it).
  - Try 2: a queued hit on the bomb ~1 s after spawn. Try 3: write a non-Stationary state at the shootable's `+0xde`.
- User, 2026-12-01: icons show; bombs only dropped on enemies' heads (the fall hit them for 2: `game damage ... lost 2`);
  the boomerang and others were our drawings, not the game's throw and animations.
- Built 2026-12-01 (third step), not yet played:
  - Bombs spawn 1.2 m up at Link with Link as creator, then get a throw speed (random direction, 3 to 7 m, 5 m/s up)
    through the XP session's `survivors_actors_named` + `survivors_body_velocity` (`survivors_xp.c`), retried for 0.5 s
    until the new bomb has a body (`lv_bombs_throw`). Logs `survivors: weapon: bomb ... thrown`, `... got no throw`.
  - Boomerang, Slingshot, Din's Fire: Link uses the game's own item: new module `host/survivors_items.c`, copied from
    the VR branch's item panel (`triforceVR\host\vr_game.c` 556-707). Item into the pouch once (`oot_pouch_change`, now
    shared from `hos_main.c`), ammo each use (5 `Item_DekuSeed`; 1 `Item_FairyBless_MP` for magic: guess), index by
    name (`main+0x58ed10`, `main+0xa668c0`), put on the item button (`main+0x1211c00(gd, button, index, 1, 1)`, gd
    `[[main+0x4c7e0d0]]`, button `[[main+0x4c7e2a8]]+0x5c0`), then ZR (bit 9) held: 150 ms, the slingshot 1.2 s (it shoots
    at the release). One use at a time, 0.6 s apart. Logs `survivors: item:`.
  - The drawn shots (`Shot`, `lv_shots_tick`, `survivors_weapons_hit`, `sv_items_hit`, the `fx` drawing) are now unused:
    delete them once the game's items are seen working.
  - Not known: whether Link stops for each use; whether the boomerang aims at an enemy (it goes along his facing);
    whether Din's Fire needs more magic.
- Played 2026-12-01 (third step): bombs are thrown from Link (log `bomb ... thrown at`), have a damage update with life
  1, but the fuse does not light with creator = Link. Link using the items through ZR works but is **not wanted**: Din's
  Fire stops Link 1-2 s, the slingshot zooms the camera and shows a reticle, and the uses clash. The user wants only the
  item itself active (lit bomb, flying seed and boomerang, the flame), no Link animation.
- So: `survivors_items.c` (Link uses items) is deleted; `oot_pouch_change` is static again. The recipe stays above and
  in `triforceVR\host\vr_game.c` if ever needed.
- Bomb try 2, in the code, not yet built: `survivors_bomb_fuse_done` (levelup) marks each thrown bomb; 1.5 s after the
  throw its damage update gets one queued hit (`sv_queue_hit`, no damage number). Log `survivors: bomb: ... hit at its fuse
  time`. Research running: the game's shoot/throw call on a shootable, the seed actor, Din's Fire's flame, the boomerang.
- User 2026-12-01: every item must be the game's own active item, launched like the bombs (no Link animation, never
  left doing nothing).
- Shootables (research, read in Ghidra, not run; `notes\ghidra\actor-spawn.md` "Shootables"): the item's shootable part
  is `[[actor+0x270]+0x3d0]`; states 0 Sleep, 1 Prepare, 2 Shoot, 3 Stationary, 4 Reflected, 5 UsedExternally; set by
  `main+0x2eab7d0(comp, state, 0)`, or gently: byte `+0x247` the state, `+0x248` = 1, applied at its next update
  (`main+0x8a6d00`). Shoot goes back to Stationary when it does not move. Start states with no thrower: Item_Bomb
  Stationary, Weapon_Boomerang Shoot, Shootable_DekuSeed UsedExternally.
- Item actors: bombs `Item_Bomb`; slingshot seed `Shootable_DekuSeed`; boomerang `Weapon_Boomerang`; Din's Fire's flame
  `ExpandFireField` (its own actor: DinFireParam, attack sensor PlayerAttack, a fire field that may light bombs).
- Built 2026-12-01 (fourth step), not yet played: one launch system in `survivors_levelup.c` (`lv_queue`, spawn with
  creator Link, `lv_launch_tick`): the bomb and the seed get shoot state 2 (`lv_shoot_state`) and a speed through their
  body; the boomerang is launched at the nearest enemy (else Link's facing) and steered back to Link after its range;
  `ExpandFireField` is spawned at Link's feet. Bombs not blown up 4 s after the throw get one hit (backup). Logs
  `survivors: weapon: <actor> ... launched ... shoot state set`, `boomerang ... back at Link`. The drawn shots and their
  renderer drawing (fx) are deleted. Damage of all items is the game's, scaled by `sv_foe_update` (x life_scale x Power).
  Unknown: whether each item acts; a boomerang back at Link stays in the world (not removed yet).
- Played 2026-12-01 (fourth step): the user says none of the four works right. Log: bombs launched with the gentle
  shoot state set, hit at the fuse time, but no explosion; 10 seeds got no speed (no body found); 1 ExpandFireField
  made, nothing seen of it; the boomerang lines were cut off by the log's line limit.
- Fifth step, a probe build: the state is set with the game's call `main+0x2eab7d0(shootable, state, 0)` (bombs 1
  Prepare then 2 Shoot; seeds 2; ExpandFireField 2 if under 2); each spawned item is watched for 4 s and logged 4 times a
  second: `survivors: probe: <actor> <addr> at <t> s: x y z, shoot state <n>` (state -1: no shootable or not valid).
- Probe result (2026-12-01): bombs: shoot state -1 when we set it (shootable not made yet), then 3 Stationary for good,
  and they barely moved (the speed did not take). Seeds and boomerangs: created (`made`) but 0 found in Link's actor
  list, so no state, no speed, nothing seen. Din's Fire: no lines (the log cap was used up by the others).
- Sixth step: each create gets its own handle slot (x3 of the create, 0x100 bytes of guest memory from
  `hos_region_alloc`); the actor is read from the slot (a pointer in it to an actor of that name), Link's list is the
  fallback. The state is set only once the shootable exists (state >= 0), within 1 s. The speed is set again each frame
  for 0.15 s. Bombs thrown 5 to 9 m, 6 m/s up. Logs per kind, and the slot's first 6 words when an item is not launched.
- Test without the user (2026-12-01, 2 runs, works): back up `triforce-game\user`, then `smoke_run.ps1 -Seconds 110
  -Keys '18:A,22:A,26:A,30:A,34:A,38:A'` with `-Extra 'HOS_INPUT_SCRIPT_BACKGROUND=1;RX_VK_SHOTS=<dir>;RX_VK_SHOT_EVERY=120'`.
  It loads File 1 (Hyrule Field, child). `levelup_start=bombs,boomerang,slingshot,din` is in the settings file. The log is
  `triforce-work\smoke.log.err`. The pictures do not show our overlay. The run changes `option.sav`: copy it back.
- The Survivors tab's own save (`user-survivors`) stood in Death Mountain Crater in a test, not in Hyrule Field.
- Seventh step, run 2026-12-01 17:40 (create without a handle slot, from the 13:42 edit):
  - Bombs: seen in pictures as the game's blue bomb, thrown from Link, lying on the grass, and exploding. The explosion
    follows our hit at 4 s (log `hit at its fuse time`). No fuse spark was seen in the pictures. The first bomb of a run
    got no speed (`body not found`); later ones did.
  - Boomerang and seed: `made`, but never in Link's actor list and the handle slot stays all zeros. The same with
    creator 0. Not seen.
  - `ExpandFireField`: found; after 0.25 s its `+0x31c` reads 0.0 0.1 0.0, shoot state 3 then 0. No fire ring was
    identified in the pictures. The same with creator 0.
- Eighth step, the user's run 2026-12-01 18:20 (log read; what the user saw is not recorded yet):
  - `lv_set_shooter`: shootable `+0x78` = the entry in `[link+0x1b0]` whose `+0x40` is Link, `+0x80` = its `+0x48` id
    (the shooter link, read in `main+0x8a6d00` / `main+0x2841a30`). With it, `ExpandFireField` reads 0,0.1,0 at first
    and a place near Link at its last probe: verified in the log.
  - Bombs are launched with the shooter set and still get the forced hit at the fuse time. Not known: a lit fuse.
  - `Weapon_Boomerang` and `Shootable_DekuSeed`: still never found, now with a search of the whole list. Guess (read,
    not tested): `main+0x8a6d00` deletes (`main+0xcefeb0(actor, 9)`) a shootable in Sleep or Prepare that has no shot
    data. The shot data is a pool entry the shooter owns; the game's shoot call is `main+0x2eb2a40(system, request)`.

- The user's word on the eighth step (2026-12-01): only the bombs work, and they do not start lit.
- Bomb fuse rule, read from `Item_Bomb.root.ainb` (not tested): the lit branch waits for (Liftable bind state) or
  (`QueryShootableGetState` == 2, Shoot), then sets `BombTimer`, plays `Bomb_Blink` and counts 240 frames. Our state
  call did not stick (the probes read 3 or 0). Ninth step, in the code, not built: for 0.3 s after the launch only the
  read value (shootable `+0x24`) is written 2, then 3; the backup hit moved to 10 s.
- `ExpandFireField.root.ainb` (read): it moves itself to its creator, grows an attack sphere over 3 counts of 30
  frames, then sleeps. No node in it plays a picture or an effect (guess: the visible fire belongs to Link's own cast).
- The real reason the boomerang and seed were never found (log `shootable update: first sight of ...`): the made actors
  are named `Item_Boomerang` and `Item_DekuSeed`, not the create names. The weapon is now taken from the hook on the
  shootable update (`main+0x8a6d00`, `hos_sv_shootable`) and flown by the host.
- In the user's run 2026-12-01 18:53: 15 bombs launched and pushed, 1 needed the backup hit.
- Built 19:00, waiting for the user's test: the name fix, bombs made 1.8 m from Link (they could start on his head), and
  a trial ELink emit `DinFire` on Link (log `survivors: effect:`; it may show nothing).
- User on that build: bombs good; boomerang moves oddly (looks hand-animated); no seeds seen; no fire.
- Read from `elink2.Product.110.belnk.zs`: user `ExpandFireField` has the key `DinFire` (it was emitted on Link, where
  it is not a key); `Item_Boomerang` and `Shootable_DekuSeed` have a `Tail` effect keyed on `ShootableState` = `Shoot`.
  `ShootableParam/Shootable_DekuSeed` has `IsPrepareVisibleOff`. The host also wrote state 5 each frame, so the
  boomerang's AI spin steps never ran.
- Next build (19:06, not yet reported on): the game's state change `main+0x2eab7d0(shootable, 2, 0)` once for the
  boomerang and seed, read state held at 2 in flight, host still sets the path, seed speed 14, `DinFire` emitted on the
  `ExpandFireField` actor. Not tried: a full game shot (`main+0x2eb2f20(shooter [[actor+0x270]+0x3d8], slot, request)`;
  the request is a ~0x1970 byte object, built as in `main+0x2dff2d0`).
- That 19:06 build CRASHED (guest read 0x10, guest lr `main+0x2ae63ac`, AI frames) right after the first boomerang was
  put in Shoot and read as 2. Do not put `Weapon_Boomerang` in Shoot without a real shot. Both changes are removed for
  the boomerang (back to read state 5). The seed keeps them (not yet seen to be safe).
- 19:09 run: no crash; seeds fly 0.87 s and end about 3 m from Link (user's sight of them not yet reported); `DinFire` on
  the fire item gave a handle (0x...ff00) for most uses.
- User's design for the boomerang (2026-12-02): not aimed at an enemy. It circles Link twice and cuts through enemies for
  low damage; more penetration and more boomerangs come from levels. Built: `survivors_levelup.c` boomerang levels have
  `pierce` (enemies cut per lap: 2,3,4,4,6) and `count` (2,2,2,3,3); each flies a spiral out to `size` (4.5 to 6.5 m),
  `BOOMERANG_LAPS` 2 laps, then a spiral in; the hit list resets each lap. Path is the host's (a speed each frame).
- User on that: NOT wanted. The game must fly the boomerang along its own path and animation; the host only spawns,
  removes and (if needed) deals damage.
- Found 2026-12-02: guest address = Ghidra offset + 0x80020000 (checked in the lift's symbols, `triforce_syms.txt`: `f_82ecb7d0`
  and `f_80d0feb0` exist, `f_82eab7d0` and `f_80cefeb0` do not). The state-change function (Ghidra `7002eab7d0`) is `0x82ecb7d0`;
  `FN_SHOOT_STATE` was `0x82acb7d0` and then `0x82eab7d0`, neither a function, so the state was never really changed before
  this. The item-removal request (Ghidra `7000cefeb0`) is `0x80d0feb0`: a shot's end now calls it with 9 (the shootable update
  does that only for a shootable with no shooter, ours name Link). Boomerang and seed damage is by distance, in 3D, so a flying
  enemy is hit too. The 19:06 crash (guest lr `0x82ae63ac` =
  main+0x2ac63ac) is in `main+0x2ac6350`, the AI node `QueryPlayerShootableInAbilityChangeArea` (Item_Boomerang AI node
  149): it uses `lVar1 = [pool entry from main+0x8a6ac0]`, else `shootable+0x168` when `[shootable+0x260]` has flag 4,
  else null, and reads `[lVar1+0x10]` -> null read. So the AI's Shoot branch needs flag 4 (own shot data) or a pool entry.
- 2026-12-09 crash, same place, at level 33: `nx2/oot_patches.py` `patch_shot_area`
  wraps the node's read `f_82864710` in `if (x1)`, so with no shot data the node reads nothing (`notes\ghidra\crashes.md`,
  "Null shot data in the boomerang's AI"). Which caller cleared the flag is not known.
- Built 2026-12-02 (native boomerang, not yet seen): flag 4 set at `[shootable+0x260]`, the real state change to Shoot
  (`0x82eab7d0`), no host speed, no host state writes; the host only logs its place (`the game flies it`) and removes it
  (state 0) after 1.5 s once it is within 1.2 m of Link, or 12 s. Host damage (`survivors_shot_hit`) is the seed's only
  now; the boomerang's hits are the game's own, scaled by `sv_foe_update`. The same flag and state change for the seed.
  Unknown: which way the game's reticle code throws it with the top-down camera.
- The 09:43 build WORKED for the boomerang (user: "working well"): holding read state 2 every frame plus flag 4 lets the
  game's AI fly it out and back (about 2.5 s, 8 m). Its own hit only stuns enemies (as in the real game): no damage.
  Both boomerangs flew the same way (the game camera's facing). The slingshot did nothing: seeds stayed at their spawn
  (shoot state read 2, `Shootable_DekuSeed` has a Dynamic body, no AI; guess: the Shoot state object sets its velocity
  from the empty shot data each frame).
- Built after that (not yet seen): (1) host damage for the boomerang again (`survivors_shot_hit`, an enemy once a second,
  at most `pierce` per second); (2) each boomerang thrown at a different angle (n x 360/count degrees): the game camera's
  yaw (`cam+0x1a4`, degrees, held by `hos_survivors_camera`) is turned by `survivors_throw_turn` for 6 camera updates,
  one boomerang at a time, and the boomerang's state is held only after 2 updates (`lv_launch_tick`); the sign of
  yaw against facing is not known, but the angle sets are mirror-symmetric so the set is right either way (Link's stick
  is turned the same few frames); (3) seed shot data written at `[shootable+0x168]` (the pool entry layout:
  `+0x88` vec3, `+0xc4` 1.0, `+0xcc` speed, `+0xd0` valid) in three ways in turn; log `survivors: seed: shot data way N`
  and `ends ... way N`: the way whose seeds end far from Link works.

- 2026-12-02, later: shot damage (seed and boomerang) is kept in a waiting list (`survivors_deal_later`) and queued in
  the enemy's own damage update (`hos_oot_damage_entry`), as the sword's is: queued from the weapon code, the game
  dropped it (the number showed, the life stayed). Run: seed hits took life 40 -> 28 -> 16. verified (log).
- The boomerang's throw: its AI step `ExecuteBoomerangCalcAndSetLinaerVelocityReticleDirection` aims at a 3D point
  (`notes\ghidra\ai-nodes-boomerang.md`). Hooks on its start and each frame write the host's aim there: the game's own
  distance, the way from `survivors_attack_yaw` (+ n x 360/count), the height along the slope to the nearest enemy
  within 30 degrees. Run: the game took the point (log `boomerang: aim`). The camera turn is still made.
- Seed: the motion-type change made the body lookup refuse it ("NO BODY"), removed. Its real state was 0 (only the read
  value was 2) and `IsPrepareVisibleOff` hides it: now the game's state change to Shoot (and flag 4) at its launch.
  Log `survivors: seed: shoot state now` prints its 6 state objects' vtables. Not yet seen.

#### Bombs and boomerangs: duds, spins and freezes fixed (2026-12-10)

The user tested the build: bombs "good", boomerangs "working". Nothing committed. Full notes and addresses:
`triforceVR\notes\ghidra\weapon-launch.md` (bombs, address reuse) and `ai-nodes-boomerang.md` (boomerangs).

- Bomb fuse: the `Bomb_Blink` animation; the bomb blows at frame 300 (about 5.1 s), then its shoot state reads 0. The host
  removes a bomb when it blows, not after a set time.
- Chain duds: a bomb has 1 life and a nearby blast takes it, which stops its fuse. The host sets its life to `BOMB_LIFE`
  (1000000).
- Address reuse: the game makes a new actor in a gone actor's memory. The host now tells them apart by the actor id
  (`survivors_actor_id`): `lv_flying_drop_older`, `lv_drop_reused`. This fixed bombs that were never lit, and a launch no
  longer takes a boomerang that is in flight or being removed (that left a frozen boomerang).
- Boomerang aim: the game's aim point is 8.3 m under Link in the top view, so the boomerang hit the ground and its AI
  sent it back at once (it spun at Link). The aim hooks (`hos_sv_boomerang_aim`, `hos_sv_boomerang_steer`) now aim level
  at hand height, write the aim again when a throw step restarts, and find each step's own boomerang (`lv_aim_own`)
  instead of matching by time.
- Safety net: a boomerang still within 1.5 m of Link 0.6 s after launch is removed and thrown again (log `never left Link`).
- Proof: bombs `bomb_test_run15.txt` (asked 87, launched 87, lost 0, blown 84); boomerangs `bomb_test_boom18.txt` (6 a
  throw: launched 66 of 66, 0 steps with the game's aim, 3 thrown again).
- Diagnostic hooks still in `nx2/oot_patches.py` (log only): `hos_sv_shoot_held` (`f_82ecd480`), `hos_sv_boom_touch`
  (`f_82ad7750`), `hos_sv_boom_hit` (`f_829ecc90`). Removing them needs a full convert.
- Test setting `extra_count=boomerang:3,bombs:2`: items added to each use of a weapon, past its caps (any weapon). The
  game's most is 6 boomerangs a throw (2, 1 count card, 3 Extra Boomerang ranks).
- Build trap: the stale object cache (see "Build and test") brought the dud bombs back once.
- Open: a white-blue glowing object 3-4 m left of Link (the orchestrator's screenshot), not looked at.

### Weapon chests

- Built 2026-12-02, not yet built into the game or played. Module `host/survivors_chests.c` (`survivors_chests_tick` after
  `survivors_levelup_tick` in `hos_main.c`, `survivors_chests_hud` in `survivors_hud_tick`).
- Weapons are no longer on the level-up cards until Link owns them. A level up offers what is not maxed, but a weapon
  (`ups[].weapon`) only once owned. A chest offers `chest_choices` (3) weapons not yet owned; with every weapon owned it
  offers what a level up would. The rule is in `lv_pool` and uses only `ups[].weapon`: new weapons and upgrades need no change there.
- One picker for both: the chest uses the level-up cards (`lv_roll(kind)`, `survivors_levelup_pad`, the pause through
  `survivors_held`, `draw_survivors_levelup`). Only the title differs (`lv_kind`: "LEVEL UP!" or "TREASURE!"). A change
  to the cards' look or input shows in both. Chests waiting (`chest_picks`) open before level ups.
- A run places `chest_start` (2) chests, `chest_ring_min` to `chest_ring_max` (25 to 40 m) from Link, spread around him.
  No more spawn over time: a boss or mini-boss leader drops one where it dies (`chest_boss`). `survivors_wave_life` says
  which enemies are bosses (`*boss`), kept in `SvFoe.chest`; the death in `sv_foe_update` calls `survivors_chest_drop`.
- Link within `chest_radius` (1.8 m) of a chest and interact (the game's A, E by default) pressed (2026-12-03; before, walking onto it
  opened it; that press is kept from the game, so he does not roll): the lid animation (`FrontOpenSmall`, `chest_play_open`) plays, the cards
  show 0.8 s later, the chest is removed after the pick. The game's own open action (its item) is taken out of the chest
  packs as they load (`survivors_chest_no_open`, from `survivors_unpacked`).
- Pots: `survivors_drops_pack` also takes `Actor/Obj_Pot_` packs, so a pot's own drop tables are emptied as the enemies' are
  (those confirmed in the game by the user 2026-12-03; pots not yet seen).
- The chest is the game's `Obj_TBox_A_01`, made with `survivors_create`. Not known: whether it shows or stands when made
  with no map data. Its place is also kept by the host, so opening and the HUD work without it. A scroll moves a chest
  with no actor as `survivors_scroll.c` moves actors near Link; the actor itself is in the scroll's kinds (`Obj_TBox`).
- HUD (`MkwVkSurvChest`, `chest[]` at the end of `MkwVkSurvivors`): a gold arrow bobbing over each chest on screen; off
  screen, an arrow at the screen's edge toward it with the distance. Drawn by `draw_survivors_chests` in `vk_menu.cpp`.
- Logs: `survivors: chest:` (placed, made, actor found, opened), `survivors: levelup: chest choices`.

### Death, Continue and Quit

- Written 2026-12-02, compiled (fast check), not yet built or played. Module `host/survivors_death.c`
  (`survivors_death_tick`, first Survivors call in Link's update in `hos_main.c`).
- The game's own Game Over stays (GameOver_00, Continue / Quit). Life is game data Int `PlayerStatus.Life` (0x31ab5580).
- At the death: the run's save copy is made the level's own save again (`survivors_level_again`, `survivors_levels.c`), so the
  game's Retry (`Sequence/Retry.module.ainb`: reloads the map, `IsLoadFromSaveData`, `SavePos`) loads the level's start.
- Continue: once Link is alive again, `topdown_field` is set to 0 for up to 0.5 s; every module reads that as the end of
  its run (XP, levels, upgrades, chests, waves, pots) and starts a new one. One second after, if Link is more than 6 m from
  where the run started, he is put there (`oot_put_link_turned`). `survivors_run_gen` counts the restarts.
- Quit: the game goes to the title; `survivors_level_end` sends `HOS_OPT_SURVIVORS_BACK` (187, `vk_api.h`) and `menu_tick`
  (`vk_menu.cpp`) opens the Survivors tab on its Level Select once the title's list is there (character kept; given up
  after 60 s). It also does this after any other way back to the title from a level.
- Not known: whether Retry reads the save file or memory (the teleport covers the place); what Retry sets life to; whether
  `SeqExecuteAutoSaveMgrLastGameOverSave` writes into the run's copy after our copy. Logs: `survivors: death:`.

### Run end screen (a win or a death)

- Written 2026-12-09, compiled (`clang -fsyntax-only`), not yet built or played. Module `host/survivors_end.c`; drawn by
  `draw_survivors_end` (`gpu/vk/vk_menu.cpp`); fields `end_open` to `end_stat` at the end of `MkwVkSurvivors`
  (`MKWVK_API_VERSION` 42).
- A win (`survivors_run_end_won`, from `survivors_waves.c`): the level's win is counted (`survivors_level_won`), and 2 s
  later the screen opens: "Victory!", entries Return to Chamber, Quit Game. Before, the Chamber loaded 5 s after the boss.
- A death (`survivors_end_died`, from `survivors_death.c`): 2.5 s after it the screen opens over the game's Game Over:
  "Link has fallen", entries Retry, Return to Chamber, Quit Game. The screen takes every button, so the Game Over gets none.
  Retry is the pause menu's Restart (`survivors_pause_restart_ask`). Return to Chamber is the pause menu's.
  Quit Game asks once ("Quit Game?"), then ends the game as the hub's Quit does.
- Stats: time, level, enemies defeated, damage taken, the enemy that hurt Link most, and kills of each enemy kind, most first.
  Items: the upgrades and weapons held, with levels. A kill is counted when its rupee drops (`sv_drops_tick`, so not with
  `rupee_drop=0`). "Hurt Link most": each life loss (`life_tick`, `survivors_perks.c`) is put on the nearest live enemy within
  4 m of Link; the game's own attacker field was not used (`enemy-damage-actors.md` has it as a guess).
- While it shows, the run is held as for the pause menu (`survivors_held`). It closes when Link is alive again or the Chamber
  loads. Logs: `survivors: end:`.
- Not known: whether Retry (a load asked for from the Game Over) works as it does from the pause menu.

### Pause menu

- Written 2026-12-06, compiled (fast check on each `.c` file), not built, not played, nothing on screen seen.
- In a level's arena (`survivors_playing()` and not `survivors_hub_live`) Plus never reaches the game, so the game's own
  pause menu does not open (`survivors_ui_pad`, `host/survivors_ui.c`). The Chamber hub keeps its Plus.
- A new Plus press opens our menu when the cards do not show, Link is alive (`Life` read 5 times a second, in
  `survivors_pause_tick`) and no menu is open. The menu has two entries: Resume and Return to Chamber.
- While it is open: Plus or B closes it. The D-pad up and down or the left stick up and down moves the choice. A takes
  it. No button and no stick reaches the game; a button still held when it closes stays kept from the game until it is let go.
- Pause: `survivors_levelup_tick` sets `survivors_held` to the cards or the pause menu (`survivors_paused`). The cards do not
  roll while the menu is open, and the menu closes if the cards show. The weapons' timers and sticks stop as they do for the cards.
- Return to Chamber closes the menu and calls `survivors_chamber_ask(0, "quit")` (`host/save_files.c`). The run ends
  (the death, the win, the load) and the tick closes the menu.
- Drawn by `draw_survivors_pause` (`vk_menu.cpp`): the cards' dark strip and trim, the title "Paused", two entries, the
  cursor and the prompts. `MkwVkSurvivors` ends with `pause_open`, `pause_sel`. `MKWVK_API_VERSION` is not changed.
- Logs: `survivors: pause: opened`, `closed`, `return to Chamber`.
- Not verified: everything on screen and in play: that Plus opens it, how it looks, that the game stays stopped, that
  Return to Chamber loads the Chamber from a level, that the keyboard key mapped to Plus does the same as the pad.

#### Cheats tab (2026-12-17)

- Written 2026-12-16, changed 2026-12-17 (the tab is always there; Only Card removed). Compiled (`clang -fsyntax-only`
  on each changed `.c` file and `vk_menu.cpp`), not built, not played.
- The pause menu in a level has a fourth tab, Cheats. No setting turns it on or off. The hub's stone menu does not
  change. The Debug tab's Only Card row is gone (`survivors_only_card` and `only_card` in `survivors_debug.ini`): this
  tab sets any card instead.
- The tab shows every card as a grid, as a sage's shop does: each weapon (owned or not), then that weapon's stat cards
  (Count, Damage, Size, Speed, Time, Pierce: only the ones the weapon has), then every other card (sword, Power, Quick
  Hands, Magnet, Pegasus Step, Heart Container, the perk cards, Din's Second Wave). Each card shows its count and its
  most (`2 / 4`; a weapon `1 / 1` owned).
- D-pad or left stick: choose a card. A: one more. X: one less. L and R: the other tabs. B: back to the Stats tab.
- One path with the cards: `lv_set` (`host/survivors_levelup.c`) sets a card's count. The run's start cards
  (`lv_give_start`) and this tab both use it. The tab's presses wait in `dbg_step` and `lv_dbg_apply` takes them in
  `survivors_levelup_tick`, under `lv_lock`.
- A weapon set to 0 loses its stat cards too: it stops and its HUD slot goes. A weapon stat card set over 0 gives the
  weapon too. A new weapon fires 0.3 s after the game goes on, as a taken card does.
- Heart Container: each step adds or takes 1 heart of max life (`survivors_perks_add_life`, which now also takes max
  life away and cuts life to the new max).
- Not done: Nayru's Love set to 0 keeps a shield already up until its time ends.
- Drawn by `draw_survivors_levelup` as `MKWVK_SURV_PICK_DEBUG` (the shop grid with no prices and the prompts Raise and
  Lower); `draw_survivors_pause` draws only the tabs over it. `MkwVkSurvivors` ends with `pause_items`;
  `MKWVK_API_VERSION` 46.
- Log: `survivors: debug items: <card> <was> -> <now> of <most>`.
- Not verified: everything on screen and in play.

### Loot: no game drops, pots

- Written 2026-12-02, compiled, not yet built or played. Module `host/survivors_loot.c` (`survivors_loot_tick` after
  `survivors_chests_tick`).
- `game_drops=0` (default): each 0.15 s, actors `Obj_Heart`, `Obj_DekuNut`, `Obj_DekuSeed`, `Obj_DekuStick`,
  `Obj_MagicJar*`, `Obj_ArrowBundle*`, `Obj_Arrow_*`, `Obj_Bomb*`, `Obj_Fairy*` within 3 m of an enemy death (`sv_foes`) in the
  last 6 s are removed. Rupees are not touched (our XP rupees). A pot's own drop is never removed. Log `survivors: loot:`.
- 2026-12-03 (not played): the drops are stopped at the source. While a level plays, `survivors_unpacked` empties the `Items` list of
  every `Drop/DropSubTable/*` in a decoded enemy pack (`Actor/Enemy_*`, `Actor/Weapon_Poe*`), also its rupees. Offline on the 361
  packs: 346 lists emptied, none left, other files unchanged. Log `survivors: loot: n drop tables of an enemy emptied`. A pack
  decoded before the level keeps its drops; the remover above stays for those. Pots and other objects keep their tables.
- 2026-12-08 (compiled, not yet played): pots, boxes and grass still dropped the game's Deku Seeds and hearts (round 13 log:
  `loot: removed the game's drop Obj_DekuSeed` at the pot's or box's place, 5 times). The grass pack
  `Obj_Plant_Grass_A_01` holds the same `Drop/DropSubTable/*` files as the pot pack (`DropTable_ResourceSupply_00`: heart,
  magic, seeds, nut, bomb, stick), and was never emptied; the `Items_Max_*` candidate lists of the `BeforeBoss` and
  `Rupee_Red2` sub tables were never emptied either. Now every pack decoded in a level that holds a `Drop/DropSubTable/`
  file is emptied: every list whose key starts with `Items`, and a single candidate with no actor name of its own gets
  the heart's Type (1872319531, `DropTable_Obj_Heart`). Offline on the grass, pot, box and Deku Baba packs: no list left,
  every candidate a heart. Not verified: which pack's copy of a shared table the game uses (the remover still catches any).
- Grass drops (2026-12-08, compiled, not yet played): each 0.1 s the `Obj_Plant_Grass*` actors are listed; one gone from
  the list within 12 m of Link counts as cut and drops a heart (`grass_heart` 0.03), else a green rupee (`grass_rupee`
  0.15 of the rest), as our own items. More than 16 gone at once is a new list: no drops. Log `survivors: grass: drops`.
  Not verified: that cut grass leaves the actor list (round 13's census went from 10 to 9 grass).
- Pots: `Obj_Pot_A_01` made about every `pot_every` (35) s (0.5x to 1.5x), at most `pot_max` (3), `pot_ring_min` to
  `pot_ring_max` (7 to 16 m) from Link. Broken by the host sword's swing (same reach and arc as the enemy hit test), a
  boomerang or seed within 1.3 m, Din's Fire within 4 m, or gone from the actor list within 30 m of Link (a bomb). A broken
  pot gets one hit through its own damage update (`survivors_deal_later`, for the game's shatter) and is removed 0.4 s
  later if it still stands. Drop: `Obj_Heart` (`pot_heart` 0.45), else a rupee (green 60%, blue 30%, red 10%).
  `survivors_scroll.c` moves `Obj_Pot` and `Obj_Heart` with the floor. Log `survivors: pot:`.
- Not known: whether a pot made with no map data shows and stands; whether it has a damage update (else it just vanishes);
  whether the game's pot also drops something of its own.

- 2026-12-05 (built, not played): every drop item is removed unless we made it. `survivors_loot_ours` (called before our own
  create: XP rupees in `survivors_xp.c`, pot drops) notes name, place and time; each 0.15 s `drops_tick` looks at every `Obj_`
  actor (no distance limit) of the drop kinds, now also `Obj_Rupee_*` and `Obj_Token_Gold`. A new one within 2.5 m and 3 s
  of a note of the same name is ours (one note, one actor); any other is removed. Covers grass, pots and packs read before
  the level. Log `survivors: loot: removed the game's drop`.
- 2026-12-05 (built, not played): pots drop `Obj_Heart`, or `Obj_Token_Gold` (`pot_token`, 0.05). Not known: whether
  `Obj_Token_Gold` can be made (if not: a heart, log `pot: Obj_Token_Gold NOT made`), and whether picking it up adds to the
  game's `Item_Token_Gold` or the run's `tokens`. `pot_heart` and the shop perks Heart Pots and Rich Pots no longer do anything.
- 2026-12-05 (built, not played): start chests at least `chest_spacing` (25) m apart: up to 24 places tried, else the one
  farthest from the others (log `chest: no place ... m from the others`). Seen before: 4 chests, always the same 4 places
  (the chest random numbers start the same each launch), two of them 13 m apart. Boss chests still drop where the boss dies.
- 2026-12-07 (built, not played): seen in the log of a Lost Woods run: both start chests 712 and 719 m from Link (as the
  crow flies), and the user saw one. The HUD drew no arrow for a chest behind the camera (`sv_plane_ndc` gives up when
  the point is behind it: far chests toward the screen's bottom). Now such a chest's arrow points from Link toward it.
  Start chests are now placed by walking distance: `survivors_walk_map` (`survivors_ground.c`) finds the shortest path
  from Link over a 2 m grid of the ground table, round rock walls (the `.rocks.bin`) and steps steeper than
  `SV_WALK_SLOPE` (0.7 m per m: picked, not measured from the game). A chest goes on a cell `chest_ring_min` to
  `chest_ring_max` walking metres away, in its own share of the circle (2 chests: opposite halves) and `chest_spacing`
  from the others; else any direction; else the old crow-flies way. Logs `chest: walking map`, `chest: N walking metres`.
  Played 2026-12-07: chests at 658 and 800 walking metres (553 and 586 m straight); the user found the walk much longer
  than 500 m and asked for 500 m as Link walks. The ring was then 490 to 510 walking metres. Not verified: that the walking
  map's path is one Link can walk (the slope limit and the rock table are the only blocks). The HUD shows straight metres.
- 2026-12-08 (written, not built): the user, on the first level on Normal, reached only level 5 and no chest (logs round 11
  and 12: chests 365 to 449 m straight; level 5 at 2:15-3:00 on the wave clock; death at wave 7, 4:15). The ring is now
  290 to 310 walking metres, and the XP curve 4 + 3 per level (was 5 + 5).
- 2026-12-08 round 15 (gen_v24): a start chest went on a plateau Link cannot reach (log: placed at 227.9 108.8 106.2,
  298 walking metres). The ground table blurs the plateau's wall into a slope of about 1 m per m, and the walking map
  only compared the heights of 2 m cells (1.4 m allowed a step), so it climbed it. Now each step is checked in pieces of
  one table texel (0.24 m), each within `SV_WALK_SLOPE`; a picked cell must also pass `survivors_ground_place` (not on
  rock, within `SV_GROUND_REACH` of Link's ground). With no cell in the ring, the chest goes on the farthest cell Link
  can walk to (log `none in the ring`); the crow-flies way is used only with no ground table. Checked in Python on the
  gen_v25 table: the round-15 spot is not reached; ring cells 99.2 to 103.3 m (floor 100, plateau 103). Not played.
  Floor mask: `<ground>.floor.bin` beside the ground table (SVGR, same grid; 1 floor Link can walk, 0 land; from
  gen_level.py's `.open.npy`), log `ground: floor mask`. When present, the walking map blocks a cell where it is under 0.5
  at the middle or 1 m to a side. Python on map_pool_extra seed 2: without the mask 1365 reached cells are land
  (98.3 to 103.0 m); with it, the ring keeps 2601 cells at 98.2 to 101.3 m. Without the file, the step rule alone applies.

### Bosses that do not finish dying

- Seen by the user 2026-12-02/03 (boss kill test, Lost Woods): bosses stay as a shell after death, or vanish and leave an
  invisible wall of their shape; Iron Knuckle (Nabooru) does not attack or die. Only bosses do it.
- Cause found 2026-12-03 (read from the packs): their death is a story event that cannot run here. See
  `docs/survivors-enemies.md`, "Boss events".
- A host module that just removed the shells (`survivors_corpses.c`) was written and taken out the same day, not built: the
  user wants the cause fixed, not the shells removed.

### Health system

- The game's life is a whole number per enemy: `[D+0x1c10]+8`, most life `[D+0x1c18]+8`, where D is the damage
  component (`hos_oot_damage_entry`'s x0). The game keeps life within most life, so both must be written.
- `sv_foe_update` (from every damage update in the arena) keeps a table of actors (`sv_foes`). The first time it sees
  an `Enemy_` actor alive, it multiplies life and most life by `life_scale` (20). Log: `survivors: life:`.
- Each hit takes `swing_damage` (20), up to `damage_spread` (0.25) above or below (`sv_damage_roll`). The hit goes
  through the game's own damage queue, so the game still does the death and drops.
- Not done: the enemy's own flinch. The queued hit (kind 9) gives no hit animation. Our overlay shows the hit instead.

### Screen overlay

- `survivors_hud_tick` (from `hos_oot_free_view`, after the top-down view is built) projects world points to the
  screen with the view matrix and the game camera's projection (`camera +0x80`: tan of half the FOV at `+0xac`, aspect
  at `+0xb0`). The renderer draws with ImGui under the menus (`draw_survivors`).
- Sword: same numbers as the hit test (`survivors_swing_yaw`, `swing_arc`, `swing_windup`, `survivors_blade_angle`,
  `survivors_reach`). The tip is at the reach. A gold fan over the whole area was tried first and not wanted.
- Health bar 2.2 m over a hurt enemy, white for 0.3 s after a hit. Damage number rises and fades over 0.9 s. White
  flash at the enemy for 0.18 s. Log: `survivors: marks:`.
- This overlay is the place to draw any new HUD (an XP bar, a level-up screen).

### Tutorial

Written 2026-12-20, compiled (fast check), not yet built or played. Code: `host/survivors_tutorial.c`.

- When: the first arrival in the Chamber with no `done=1` in `Hyrule Survivors\survivors_tutorial.ini` and no run or win in `survivors_progress.ini`; or the stone menu's Tutorial entry (the Chamber loads again first). Until `done=1` is written (the end, or Skip), the welcome shows at each arrival.
- The Chamber is clear while it runs: no level portals, pedestal, stone, warp portal or shop; the sages are removed each second for the first 10 s (`survivors_hub_clear`). The game's HUD stays hidden; Link cannot lose health (as `survivors_god`).
- The welcome: Tutorial or Skip. Skip writes `done=1` and loads the Chamber again (the normal room). The stone menu's Skip Tutorial does the same.
- First, after Tutorial at the welcome: the Auto Attack and Auto Aim rows (saved in `survivors_debug.ini` as `auto_attack=`, `auto_aim=`). The steps follow the choice: Auto Aim on skips the aim step; Auto Attack on skips the held "press attack" box, and the hit and kill steps ask Link to walk close (auto attack is on in the hit step and from the kill step, off in the block steps).
- Steps: move 6 m; aim round 180 degrees (in the Classic view the mouse turns the camera and Link faces the way he walks, so the step counts the turn of his walking direction, from his position each frame); switch the view (R3 / the `key_rs` key, C by default) to Classic or Survivors, then switch back or keep it with interact (every step works in both: the block step reads ZL itself in Classic, where `survivors_blocking` stays 0); a Stalchild 9 m ahead; when it is within 4 m the game holds and the box asks for attack (ZR / left click); a sword hit; then block (ZL / right click): held 3 s near the enemy, or a `Guard*` state other than `GuardFailHit` (every shield hit in the logs gave `GuardFailHit`, which sets the 3 s count to 0); kill it; the rupee, XP bar flashing, held until interact; pick it up (a level is given if the XP did not reach one); the cards, with no box (the user, 2026-12-20: not helpful); two chests; the chest's weapon card; a wave of 8 enemies with the clock from 9:30 to 10:00; then the boss portal at (0, 99.962, -6). Interact within 3 m writes `done=1` and starts the Lost Woods on difficulty 0 (Normal, the easiest).
- Each step passed shows a check mark for 1.2 s. The box's prompts follow the device used last (`hos_input_last`), not the game's prompt face. Left click is the game's Y by default (`key_y=1`), so Y now attacks like ZR in the arena (`survivors_ui_pad`). Logs `survivors: tutorial:`.
- Built by another session and played 2026-12-20: left click did not attack (fixed, not yet built), the prompts showed the pad with keys in use (fixed, not yet built), the block passed on `GuardFailHit` (fixed, not yet built). After the tutorial, Lost Woods had no chests: the tutorial left the chest code's `started` set, cleared now in the hub (`survivors_chests.c`). While blocking, the mouse did not turn Link: the block now takes the cursor's way too (`mouse_way` in `survivors_move.c`). Both fixed, not yet built.
- Not verified: the state the game gives for a blocked hit; that a Stalchild walks to Link in the Chamber; that the map's sages can be removed.

### Interaction prompt

Written 2026-12-20, compiled (fast check), not yet built or played. Code: `host/survivors_interact.c` (which thing Link is at, and its word), `draw_survivors_interact` in `gpu/vk/vk_menu.cpp`, the `act_*` fields of `MkwVkSurvivors` (API 53).

- Drawn with the game's own prompt pictures, read at the first show from `prompts/Common.bntx` beside the exe (BC4 masks `DoCommandBase_00`, `DoCommandBaseGrd_00`, `DoCommandBaseEdge_00` of layout `DoCommand_00`, 267 x 107): the button in the round part, the word on the bar, the bar stretched to the word. The tints (dark fill, dark shading, white edge) are ours: the game's colours are in the layout's materials, not read yet. Without the file, a plain dark box.
- Our own box under Link, for every thing Link can use: a chest "Open", the tutorial's portal and the level portals "Enter", the gossip stone "Menu", the Chamber's portal "Choose level", the pedestal "Become adult" / "Become child", a sage "Shop".
- The button follows the device used last, during play (`hos_input_last`): the pad's A icon, or the key bound to the game's A (`key_a`, E by default).
- The game's own prompt (`UIDoCommandScreen`, `DoCommand_00`) is not used: it reads its button font once, at the start, so it cannot switch to and from the keyboard during play (`host/prompts.c`), and it shows only for things with a game action. It stays hidden in the hub, and the chests keep the game's open action taken out (`survivors_chest_no_open`).
- Every press reach is 1.8 m (the user, 2026-12-20): `chest_radius`, `HUB_STONE_REACH`, `HUB_PORTAL_REACH`, `LEVEL_PORTAL_REACH`, `PEDESTAL_REACH`, `SHOP_REACH`, `TUT_PORTAL_REACH`. The box shows at the same reach.
- Hidden while the cards, the pause menu, the end screen, a shop page or a held tutorial box shows.

### See-through cut

- What it does: in the top-down view, a circle round Link is cut out of the objects in front of him. A pixel in the
  circle is cut only where the place behind it, at Link's height, is a place he can walk to and stand. So a surface with
  a drop, a lower floor, solid rock or a floor above him behind it is drawn. The soft edge is a dither.
- Version history: 2026-12-19 a ray grid (128 x 72 rays per camera through the places map) passed the offline level
  test but showed big black blocks in the game on a custom level; it was removed (copy in
  `triforce-work\removed\see_through_cut_2026-12-19\`). 2026-12-20: the circle with the walk test, below.
- Settings in `triforce_survivors.ini`, read while the game runs: `see_through=1` (0: off), `see_through_radius=4.5`
  (the circle's radius at Link, metres), `see_through_edge=0.5` (the soft edge inside it, metres),
  `see_through_floor=0.5` (metres above Link's feet a pixel must be to be cut), `see_through_bones_bytes=0` (0: off; a draw
  with 7+ vertex inputs and a vertex c3 buffer of this size or more is a model with bones and is never cut; at 48 the
  rocks of Death Mountain, 49 to 96 bytes, are not cut; at 2049 enemies are cut; off by default since editor props are such models: the 16 actors nearest Link named Enemy_, Npc_,
  Dm_Npc or Animal_ (the actor census, places read live) are left whole instead, 1 m round each from 0.5 m below to 3 m above its place, set 1 binding 0 vec4s 10 to 25),
  `see_through_loose=0` (test bits, `loose()` in `gpu/vk/vk_sv_cut.cpp`).
- Where the map comes from: the game's own collision files, the same on every map. `host/nn_fs.c` (`host_path`) tells
  `survivors_see_through_file` each read-only file the game opens; it keeps those under
  `Phive/StaticCompoundBody/<Map>/` (`*.bphsc.zs`). The file format: wiki `notes/ghidra/survivors-see-through.md`.
- Places map (host thread, `host/survivors_see_through.c` and `host/survivors_see_through_map.c`): 256 x 256 samples
  every 0.5 m round Link, made again when he is 32 m from its middle. A flood fill from Link's feet (steps of 0.6 m at
  most) finds where he can walk. Published per sample: the floor height, and kind 1 where he can stand (a floor no lower
  than 4 m below him). With no collision file over Link: the ground table round him.
- Renderer (`gpu/vk/vk_sv_cut.cpp`): the map goes to a GPU buffer (set 1 binding 2, 4 slots of 256 x 256 floats; the
  floor where kind is 1, else -1e30, and -1e30 on the map's border) when it changes. Per pixel, the shader patch
  (`gpu/vk/sv_cut_spirv.h`): the view ray from the camera through the pixel meets the flat plane at Link's feet height;
  the 4 map samples round that point are blended, each 1 where its floor is from 2 m below to 1 m above Link's feet
  and every sample within 1 m of it is walk too (the map is shrunk by 1 m before upload, so no cut reaches a path's edge).
  The cut is that blend times the circle's soft edge. A pixel within 0.4 m of the walk floor under it is ground and is
  not cut. A small cone (0.7 m round the line to Link's middle, up to 0.6 m
  before him) is always cut. A draw with a pixel within 0.25 m of the line from the eye to Link's head (1.2 m above his
  feet), before it, marks itself (it covers Link fully now; a low step over his legs does not) (set 1 binding 1); it is cut for 12 frames
  after its last mark, and fades back over 6. The circle's radius is set for a camera 19.4 m from Link; nearer, it
  shrinks with the distance (to 0.4 of it at least). A draw drawn over a spot where such a draw was cut in the last 3 frames,
  in the circle and over the walk path, is cut the same way (16-pixel screen cells in binding 1). Never cut: inside Link's column (0.35 m round him, up to 2.2 m above his
  feet), and pixels less than `see_through_floor` above his feet. Which draws get the patched shader: they test and
  write depth, write no blended colour, draw into the scene's colour target or a depth-only target of its size, and are
  not a model with bones.
- Log: `vk: sv cut: ready (...)` once, then `vk: sv cut: frame <n> camera <id>: ...` lines with the map's size, its uploads and the
  circle's radius.
- Test: `python -I -B tests/test_sv_cut_spirv.py --cxx <clang++>` builds `gpu/vk/tests/sv_cut_spirv_test.cpp` (a CPU
  copy of the shader's rule on a made-up map, and the patched modules through spirv-val). No game files.

## Roadmap

The roguelite layer (the Chamber of Sages hub, tokens and medallions, permanent upgrades, difficulty, character unlocks):
plan and status in `docs/survivors-hub.md`.

Each item is one session. "Know" lists what is already found; "Find out" lists the open questions.

### 1. Experience: rupees from enemies, XP bar, levels

Module: `host/survivors_xp.c`. **Drops, XP, levels and the rupee magnet done 2026-12-01** (see "Experience" in Work
done). Bigger rupees (`rupee_scale`): played 2026-12-10, the user: "working".

- Answered: the rupee actors are `Obj_Rupee_Green`, `_Blue`, `_Red`, `_Purple`; our create call makes them. A pick-up
  is the wallet (`PlayerStatus.CurrentRupee`) going up. XP is the rupee's value (green 1, blue 5, red 20). Level 2
  takes 5 XP, each next level 5 more. Rupees fly to Link within 5 m (through their Havok body).
- Still open: whether the game also drops its own items on these deaths (not checked).
- Ideas not done: a rupee kind by time in the run (more blue and red later); a sound or a flash at the pick-up.

### 2. Level-up screen and upgrade choices

**Built 2026-12-01, not yet played** (see "Level up" in Work done). Left: a play test; a real pause.

Module: `host/survivors_levelup.c` (its drawing: its own function in `vk_menu.cpp`).

- Know: `survivors_level_ups` (`survivors.h`, from `survivors_xp.c`) counts the level ups not yet spent. Take one
  off it for each choice made.
- On a level up the game pauses and offers a few choices (3 is usual). Choices are the child items, each used by
  itself on a timer, plus sword upgrades.
- Item ideas: bombs thrown in a random direction every 5 s; the boomerang sent out and back; Deku nuts that stun;
  the slingshot at the nearest enemy; sword upgrades (`swing_scale`, `swing_damage`, `attack_ms`; the Master Sword
  look as a late upgrade, the Kokiri Sword look as the start).
- Two ways to show the screen:
  - Our own overlay (ImGui, like the health bars), with the game paused. Full control of the look; needs a pause and
    the pad input taken for the choice.
  - The game's own item screen or pause menu. Looks native; harder to fill with our own choices.
    `notes/ghidra/hud-ui-screens.md` has the item wheel (ShortCut_00 can be opened by code, verified 2026-11-22) and
    `PauseMgrHeap`.
- Find out: how to pause the game world (the game's pause, or stop the arena's updates); how to take the pad input
  for the choice.

### 3. Auto items: the weapons themselves

**First versions built 2026-12-01 in `survivors_levelup.c`** (Bombs, Boomerang, Slingshot, Din's Fire; host-drawn, not game actors). Left: play test and balance; later, the game's own bomb or boomerang actors for the look.

Modules: one per item, `host/survivors_bombs.c`, `host/survivors_boomerang.c`, ...

- One session per item, after item 2 exists, or before it with a setting that turns the item on.
- Bombs: spawn a bomb actor next to Link, give it a throw speed in a random direction, let it explode. Find out: the
  bomb actor's name; does its explosion damage enemies through the game, or do we deal the damage (as the sword does,
  in `hos_oot_damage_entry`, with a radius test).
- Boomerang: the game's own boomerang throw, or our own path with a hit test along it.
- Each item needs: damage (same health system), a cooldown, stat cards for upgrades, and a look on screen.

### 4. Enemy waves

**Built 2026-12-01, not yet played**: `host/survivors_waves.c`, setting `waves=1` (default; 0 brings back the spawn
list). The table, health and open questions are in `docs/survivors-waves.md`. Enemy quirks (what each one needs, when it can be used): `docs/survivors-enemies.md`.

**Zones, written 2026-12-02 (compiled, not built or played)**: one enemy set per zone (field, forest, mountain, water,
desert, graveyard), chosen by the map's name or `TRIFORCE_SURVIVORS_ZONE`; the field goes on endless after its boss. The
kinds come from the enemies the game places in each zone's maps. See "Zones" in `docs/survivors-waves.md`. Next: play
each zone and swap the kinds the log calls `NOT seen alive`; add the four missing levels (mountain, water, desert,
graveyard: a save and a stripped map each) to `gpu/vk/survivors_select.h`; a night hour for the graveyard.

Module: `host/survivors_waves.c` (it takes over from `survivors_spawn.c`). Items 4 and 5 both touch the spawn code: do
them in one session, or one after the other, never at the same time.

**Enemy life tiers (2026-12-10; compiled with `clang -fsyntax-only`, not built or played).** The user (round 5
log, `triforce-work/logs/triforce_log_round5_user.txt`): "the skeleton is extremely tough early on", the player may not
have a first item yet. The skeleton is `Enemy_Stalfos_Weak`, the forest's 3:30 mini-boss group (2 of them).

What the round 5 log shows (forest, Normal, the 10 minutes before the boss room, log lines 169161-217772). Life was the
old table value x (1 + 0.12 x minutes). Link's sword (no item) took 15-24 a hit, 19 on average (`survivors: hit` lines).

| Kind | First in the log | Life seen | Sword hits to kill (19 a hit) |
|---|---|---|---|
| Gohma_Larva | 0:00 (wave 1) | 40-86 | 3-5 |
| Dekubaba | 0:00 (props) | 30-65 | 2-4 |
| Bubble_Green | 0:45 (wave 2) | 33-66 | 2-4 |
| Keese | 1:30 (wave 3) | 26-42 | 2-3 |
| Wolfos | 2:30 (mix-in) | 195-276 | 11-15 |
| Bubble_Blue | 3:00 (wave 5) | 55 | 3 |
| Stalfos_Weak | 3:30 (mini-boss group, 2) | 852 each | 45 each |
| Floormaster_Little | 4:15 (wave 7) | 60-83 | 4-5 |
| SkullKid | 5:45 (mix-in) | 254 | 14 |
| Moblin_Club | 7:00 (mini-boss group, 3) | 1104 (leader) | 59 |
| Moblin | 8:00 (mix-in) | 294 | 16 |
| Floormaster | 8:20 (mix-in) | 403 | 22 |

The first Stalfos_Weak took its first hit at 3:35 and was at life 20 at 5:14: 1 min 39 s for one. The second still had
280 life at 5:50. The first item (Din's Fire) came after 4:15 (log line 188844). Level 15 at 9:00.

The change: two drafts were dropped (all enemies switching tier at 3:30 and 7:00; a random tier roll). Now each wave
slot names a tier, and a harder tier spawns the game's own harder version of that enemy, with one fixed life per
version. Design, families, lives and what spawns in each zone: `docs/survivors-waves.md`, "Enemy versions (tiers)".
Damage to Link and move speed are each version's own game values. Weak spots and guards (a larva's eye, a Wolfos's
back) are not kept by our slash hit: left for later (the user, 2026-12-10).

- Replace the fixed spawn list with waves: early waves of weak enemies, then mixed and bigger groups; spawn counts
  that grow with time.
- Know: `oot_spawn_test` spawns from `spawn` in turn, every `spawn_every` seconds, up to `spawn_max`.
- Decide: a wave table (time, enemy kinds, count, ring distance), in the settings file or in code.
- Enemies in the field that the game spawns itself (Peahat, ReDead, Business Scrub, Skullwalltula seen in the log)
  are scaled too. Decide whether to keep or remove them in the arena.

### 5. Spawn height

Module: `host/survivors_spawn.c`.

- Spawns are at Link's feet height plus 1 m (`oot_spawn_test`). On slopes they land too high (up to 2 m above the
  ground) or inside it.
- Find out: a ground height test at the spawn point (a ray cast down, or the enemy's own fall to the ground).
  `notes/ghidra/actor-spawn.md` lists earlier tries: enemies spawned inside rock or with no ground fell or stood
  idle. `notes/ghidra/physics.md` has the physics notes.

### 7. Story areas as levels (one tile repeated)

Goal: each level is a story area (Kokiri Forest, Lost Woods, Hyrule Field, Kakariko, Death Mountain, Zora's Domain), its
ground built from that area's real terrain tiles, props spawned on top for variety.

- Terrain (read 2026-12-02): `romfs\TerrainArc\<Map>.tscb` lists the tiles; `<Map>\<name>.hght/.mate/.*.extm` are each
  tile's height, material and baked light. Header: `+0x10` world scale (500), `+0x34` material count, `+0x38` tile count,
  `+0x74` / `+0x78` relative offsets to the material and tile lists (each a list of relative offsets). A tile record:
  x, z, size (fractions of the world scale, centre), name pointer at `+0x60`. All pointers are forward.
  Both maps have the same 90 materials. A tile's name is its grid place (Z-order code): every tile needs its own name,
  or the game crashes (read guest 0x15, seen 2026-12-02). Tile record `+0x9c`: lowest and highest height (x 800 m).
  `.hght` is TARB + zstd; the block at `0x2c + [0x2c]` holds the heights as floats (x 800 m), 260 x 260 for a 62.5 m tile.
- Collision is not made from the tiles (seen in play: Link walked on Hyrule Field's old ground). It is in
  `romfs\Phive\StaticCompoundBody\<Map>\*.bphsc.zs` (zstd, dictionary `zs.zsdic` from `Pack\ZsDic.pack.zs`): a Phive file
  (type 2) holding Havok tag files (`TAG0`, Havok 2025.2). Lost Woods' ground is the last tag file: one `hknpMeshShape`,
  622 `GeometrySection`s (0x40 each: relative views at +0 bvh, +8 primitives, +0x10 vertex bytes; +0x20 u32[3] offset).
  Vertex = (offset + u16[3]) / 512 m. A primitive is 4 u8 indexes (a triangle when c == d, else a quad). 68,189 points,
  104,229 triangles, x and z 0..250, y 89..118. Mesh x,z = tile x,z + 125: all 16 detailed tiles match their heights.
- Collision that matches the tiles works (played 2026-12-02, Link stands at 160.0 m and walks, no crash in 70 s):
  `make_collision.py` copies the Lost Woods sections under one tile into Hyrule Field's parts X7..X9 / Z7..Z9
  (`HyruleField_Child_X{i}_Z{j}`, part at -2000 + 250 i), one copy a part. Moving a section needs three changes:
  the offset at +0x20, the box origin `bitOffset` int16[3] at +0x38 (with scale f32[3] at +0x2c), and every box in its
  tree (Aabb8: a box in metres is (bitOffset + u8) x scale). The height lift (52 m) goes in the place entry's y.
  An empty slot in the top tree is node 0 in an inner node and 0xFFFFFFFF in a leaf; -1 in an inner node crashes.
- Ground pictures: Lost Woods tiles drawn inside Hyrule Field flash bright and normal on every other frame (seen with
  `RX_VK_FLASH=1`). The cause is the tile's material layers (the first block of the `.hght`, 8 layers of 260 x 260
  4-bit values), not the heights or the record. Probable reason, not proven: Hyrule Field's terrain lacks the Lost
  Woods materials. Working setup, 0 flashes, flat dirt floor: `VIS_SRC_MAP=HyruleField_02 VIS_SRC_TILE=3600000C0A
  VIS_FLAT=0.2 VIS_PART=hght python -I make_tiletest.py`. A Lost Woods look needs the Lost Woods map itself.
- Lost Woods level (2026-12-02): one save per area; every map is an arena. The mod strips the area:
  - `strip_banc.py LostWood LostWood_Child` with `KEEP=StartPos`: all placed actors gone but the start points. The 85
    `DestinationAnchor`s are removed too (one was at the old exit, 0 100 20).
  - `strip_extra.py`: no preload of the next area, no foliage. `make_lostwood_collision.py`: a flat floor at 99.47 m, 8 x 8
    tiles of 62.5 m, -250..250.
  - `set_param.py LostWood_Child VolumeStatsMode HeightMapParam`: those two keys dropped from the map's GameBancParam. After
    this and the anchors' removal Link no longer died at about z 20-25. Which of them was the kill zone is not known.
    2026-12-03: `strip_extra.py` made this file again from the game's own and so brought both keys back; on the generated
    floor Link then lost a heart at a time in open floor, away from any wall (log: `SlippingDownLand`, then
    `DamageLStand`, Link put back near by). `strip_extra.py` now drops both itself. It also turns off the scene's static
    depth shadows (`SceneShadowSetting` `IsEnableStaticDepthShadow`, `IsEnableStaticLocalDepthShadow`): shadows of the
    map's own cliffs and trees made once, drawn over the generated floor. Neither fix seen in play yet.
    Without `NavMeshMgrMode` the game crashed once (`SelectorBSABrainVerbUpdater`, an enemy's brain, right after a scroll);
    the key is kept now. That it was the cause is not proven.
  - `strip_boxes.py LostWood_Child`: the 317 boxes of `PreComputedCulling/LostWood_Child/Boxes.bbox` (each names a list
    `PreComputedCulling/RuntimeId/<id>.bcul`) are moved far below the map. The floor still had gaps after it (2026-12-02). Writing the
    top-down eye into the view did not fix them (removed), nor did a floor of one 500 m piece (`one_tile.py`, undone).
  - `hos_sv_floor_pieces` (`host/survivors_scroll.c`, a hook on main+0x41d720 from `nx2/oot_patches.py`): while Survivors plays
    the test of each floor piece against a view (its planes, then the occlusion buffer) keeps every piece. Played 2026-12-02: the floor stays.
  - Flicker like z-fighting (2026-12-03, cause probable, not yet seen fixed in play): `LostWood_01.tscb` had all 4 LOD levels
    (1 x 500 m, 4 x 250, 16 x 125, 64 x 62.5) filled with the same flat tile at 99.47 m (`make_tiletest.py`, `COARSE_MAX`),
    so each spot had 4 copies at one height, the coarse ones with the texture stretched 2x to 8x; with every piece kept,
    they fight. Dropping the coarse tiles (`finest_only.py`) left no ground at all (seen 2026-12-03): the game reaches the
    fine tiles through their parents, and the original coarse tiles hold real ground (one LOD drawn a spot). Now
    `sink_coarse.py LostWood_01` puts all 85 back (from `triforce-work\LostWood_01.alltiles.tscb`) and gives the 21 coarse
    tiles their own `.hght` 1.5 m under the floor, so the 62.5 m tiles are always on top. Seen in play 2026-12-03: the ground is back, the flicker stays, so the
    stacked LODs were not its cause. Next suspect (not built yet): `hos_sv_floor_pieces` keeps every piece in every view,
    the shadow views too (the caller flags view kinds 5..9), so the floor would shadow itself (shadow acne). The hook now
    leaves kinds 5..9 to the game's test and logs each view once (`survivors: floor view`).
    Seen in play after that build: kinds 5..7 test 0 pieces (not the cause); kind 9 (149 pieces, probably the camera)
    left to the game's test shows the stripped props again, so the 165 "floor pieces" are the map's models too. The
    setting `floor_keep_views` (default all, read again while the game runs) now picks the kinds; not built yet.
    Coarse tiles sunk 30 m (`sink_coarse.py LostWood_01 30`): no holes seen, so the coarse geometry is not drawn in view.
    The user's screenshots (2026-12-03): not a flicker but the ground texture shifting and blurring across a boundary
    that moves with the camera, a curve in one shot, a rectangle in another. The log's bake write-back (the tiles'
    GPU-drawn normal maps, `gpu/vk/vk_texture.cpp`) lost none. Next test: `camera_height` in the settings (live): if the
    boundary moves with it, it is the game's terrain texture detail by distance from the camera.
    User, after that: not about distance; often right under Link's feet, sometimes a wedge with straight edges from a
    point (triangles). Suspect: something else at the floor's own height (the map's ground models, hidden from the camera
    but kept in views 1..4). Test (data only): `lift_fine.py LostWood_01 0.5` lifts the 64 fine tiles' pictures to
    99.97 m (collision stays at 99.47 m; `lift_fine.py LostWood_01 0` puts them back).
    Result: no change, so no second surface at that height; put back to 0. Zoomed out, the dark patches are rectangles
    of several sizes on the tile grid (tiles, halves, quarters): the terrain's own patches. Suspect now: the hook writes
    01 for every piece, and if a piece's 2 bits are a detail level, the depth and colour passes may draw different
    versions of a patch (a patch fighting itself). Setting `floor_value` (0..3, default 1, live) with
    `floor_keep_views`; not built yet. Live tests after the build: floor_value 0, 2, 3; floor_keep_views 0,9 and 9.
    Played 2026-12-03 (built): floor_value 0, 2 and 3 all hide the floor (only 01 draws a piece); floor_keep_views 0,9
    still flickers (the shadow views are not it); none: the floor patches flicker on and off and much is missing;
    `RX_VK_OCC_QUERY=0` with all: still flickers (not the occlusion counts). Settings back to all / 1.
    **Cause (probable, fits every test):** the terrain picks each patch's detail level (fine 62.5 m tile or a coarse
    parent) by the game's own camera, which stays behind Link at head height: `oot_build_topdown_view` only replaces
    the view matrix. Patches far from that camera but on our screen get a coarse level, switching as Link and the game
    camera move. The coarse copies showed as a stretched texture (same height), a shifted blur (1.5 m down), dark
    patches through the fog (30 m down) and no ground (removed). Fix to find: the terrain's detail choice reading the
    top-down eye, or always the finest level (research in Ghidra, then a hook).
    Found (Ghidra 2026-12-03, `notes\ghidra\terrain.md`): the terrain never reads a view; one centre per scene, set each
    frame from the object named "Main" (probably the game camera), picks both the detail and which tiles stream in.
    `hos_sv_terrain_center` (`host/survivors_scroll.c`, hook on main+0xa1ba20 from `nx2/oot_patches.py`) writes Link's
    feet into it and multiplies the detail distance scale by `terrain_lod_scale`; `terrain_center=0` turns it off. Both
    live. Logs `survivors: terrain centre` every 2 s (the game's centre against Link's). Built and played 2026-12-03: still flickers, and no
    `terrain centre` line came: the hook never acted. It now logs its calls and why it turned each away every 5 s
    (`survivors: terrain hook calls`). Cause found in the decompile: the scene is x0 and the slot w1 (the hook read x1/w2).
    Fixed, and `hos_sv_terrain_move` (hook on main+0xa1bd70) writes Link's feet into the centre it gets in x2.
    Played 2026-12-03 (built): both hooks act (about 60 calls a second); the game's own centre ("Main") was about 4 m
    from Link and 1.6 m up, so not a far camera. The flicker is gone standing still and stays while Link moves: the
    detail switches at a short distance from the centre, on screen. `terrain_lod_scale` 8: no floor; 2: floor, still
    flickers; 4: the game crashed in its terrain code (a write past a list: more fine tiles than it holds). Back to 1.
    So the swaps stay; what shows is that our coarse tiles are one 62.5 m tile stretched 2x to 8x. `.hght` layout (read
    2026-12-03): header +0x1c holds 0x18, so the material block is at +0x34: 8 layers, each a 260 x 260 grid of 4-bit
    weights (33800 bytes a layer); the heights at +0x2c + [+0x2c] are in the GPU's swizzled layout (0x66000 bytes).
    Test now: `sink_coarse.py LostWood_01 0` (coarse tiles at the floor's height) and `uniform_mat.py LostWood_01` (each
    layer one weight everywhere: 8, 7, 0...), so a stretched tile looks like a fine one. Played: still flickers. Then
    `flat_bake.py LostWood_01` (the bakes .adult/.child.bake_ao/.bake_gi.extm: TARB + zstd, BC texture blocks at raw +0x34,
    size at +0x30; AO all one white block, GI all zero): every tile identical, played 2026-12-03: still flickers (and odd
    light), so the tile content is not the cause; the swap itself shows. Bakes restored (`flat_bake.py ... --restore`;
    backup `triforce-work\LostWood_01.bake_backup\`); `.mate` and the bakes are the same file on all 85 tiles.
    Next (built 2026-12-03): `terrain_center=2` (the default) holds the centre at x, z 0 and Link's height rounded to 10 m;
    the scroll keeps him within 0.75 tile of it, so no tile should swap while he walks. Played 2026-12-03: the flicker
    is gone. Solved. The tiles still carry the test's uniform material (`uniform_mat.py`); `lift_fine.py LostWood_01 0`
    then `sink_coarse.py LostWood_01 0` put the floor tile's own ground back.
- Tile variety (2026-12-03, built, not yet seen in play): `make_variety.py` (triforce-tools `survivors_tiles`) fills
  Lost Woods' floor with a 2 x 2 block of the map's own tiles (`030000000F, 030000001A / 0300000025, 0300000030`, the
  maze's middle; `VAR_PATTERN` picks others), repeated every 125 m, so `scroll_tile=125`. Read 2026-12-03: the 16 real
  Lost Woods tiles are the 4 x 4 block at -125..125; each `.mate` holds two 260 x 260 planes (4 material ids a texel,
  then their weights) in the GPU's block-linear layout (17 GOBs wide, 16-GOB blocks, 417792 bytes a plane; inside a GOB
  y bit 1 is +32 and x bit 4 +64, not the order first assumed); the `.hght` material block is 8 row-by-row nibble
  planes. Neighbours share 4 texels on each edge (a tile is 256 unique texels plus 2 each side). The block's inner seams
  match; on its wrap seams (x and z = 62.5 + 125 k) a 12-texel strip each side is plain grass (the plain tile 030000000C's
  texel), and where the main material differs across the seam the script writes a blocker spot to
  `triforce-game\survivors_seams_LostWood_01.txt` (48 spots, every 3 m along a cut). The coarse tiles sample the same
  pattern every 2, 4, 8 texels (their bakes are the plain tile's). Heights stay the flat floor's (99.47 m).
- Props (`host/survivors_props.c`, 2026-12-03, built, not yet seen in play): the level's own props (`prop_kinds`, the
  Lost Woods Land_Kokiri_* trees, mossy rocks, mushrooms, stumps) scattered by a hash of 10 m world cells (Link's place
  less the scroll, so the layout never repeats), made within `prop_radius` of Link through `survivors_create_turned`
  and removed past it; blockers (`prop_blockers`) on the seam spots, `prop_seam_fill` of them, so seams read as hedges
  with gaps. A scroll moves them (`survivors_actor_shift`). Logs `survivors: props:`.
  Deku Babas (2026-12-04, built, not yet played): in the forest zone the same code places `Enemy_Dekubaba` by the seed
  (`baba_cell` 25 m, `baba_chance` 0.35), on the ground (`up` 0), and only where the ground is within reach of Link's.
  They are not wave kinds, `survivors_chase.c` skips them (it moved far ones back to just off the screen, 1 m up, where a rooted
  Baba floated), and a scroll moves them through the global scroll only. A killed one comes back when Link leaves
  `prop_radius` + 12 m and returns.
  Crash fix (2026-12-06, compiled, not yet built or played): a scroll moved a Baba 250 m off its home; back in its wait
  state it got the go-home brain verb 18, which its brain has no child for, and the game crashed (2026-12-04 five times,
  2026-12-06 16:07). `chase_home` (`survivors_chase.c`) sets the Baba packs' `HomeReturnDist` to 1e9. Details:
  `triforceVR\notes\ghidra\crashes.md`, "Cause".
  Played 2026-12-03: all 53 Land_ props were made and found, but a Land_ prop made at run time is only its model: no
  collision (its pack has a shape but no rigid body: the map bakes Land_ shapes into its static compound), no leaves
  (the foliage system, stripped), dark. Now the defaults are Obj_ actors with their own static body and live light:
  `Obj_Tree_A_01/02`, `Obj_Plant_Grass_A_01` (cuttable), `Obj_BrokenBox_A_01`.
  `Obj_BrokenRock_A_01` (bombable) was taken out 2026-12-08: made at run time it has no baked-light entry (the map gives
  its own 3 one), and round 17 showed a black rock of its size among the evenly lit rocks (the user chose removal).
  Round 18 without it still showed a dark rock, so whether it was that rock: not known.
  Also seen: each source tile's own bakes made tiles very different in light (the old cliffs' shadows), and the rock
  material (27) shows hard stepped edges on the flat floor; `make_variety.py` now gives every tile the plain tile's
  bakes (`VAR_BAKE=plain`) and turns 27 into grass (`VAR_REMAP=27:11`): 19 seam spots left. Not yet seen in play.
  Seen too: big leaves close to the camera, "old props very high" (probably the tall Land_ tree's crown): to check.
  Boxes (2026-12-07, compiled, not yet played): a broken `Obj_BrokenBox_A_01` dropped the game's own items. Its pack has
  the pots' drop tables (`DropTable_ResourceSupply_00`: heart, magic, nut, bomb, stick, range weapon; read offline with
  `zsdic_lib`), so `survivors_drops_pack` now empties `Actor/Obj_BrokenBox_*` packs too. A box prop whose actor leaves the
  list within 30 m of Link drops a Gold Skulltula token (`survivors_loot_token`). Not verified: that a broken box's actor
  leaves the list. Logs: `survivors: props: Obj_BrokenBox_A_01 at ... gone`, `survivors: box: drops Obj_Token_Gold`.
  Played 2026-12-07 (`test_boxes=5`): broken boxes leave the actor list and each drops a token (verified, log). A token
  picked up still shows on the ground (the user). At each pickup the list held 0 `Obj_Token*` actors anywhere (log,
  `tokens_clear`), so the host cannot remove it. Run 2026-12-08 08:10: a made `Obj_Token_Gold` is listed as
  `Item_Token*` (count 0 -> 1 -> 2 -> 3), and a pickup does not lower that count (log): the token left on the ground is
  that actor. `tokens_clear` now removes the nearest `Item_Token_Gold` within 8 m. Played 2026-12-08 10:40: the token
  goes at pickup (user, log `tokens: removed the picked-up token`). The user still sees the token about 1 s after the
  hit; the token is made in the same 0.1 s check as the box leaves the list (log times). The token's AI
  (`Item_Token_Gold.root.ainb`) has no wait step (read). Now (2026-12-08, compiled, not yet played) the box's life
  (actor `+0x1c10` -> `+8`, as `sv_life` in `survivors_combat.c`) is read each tick and the token is made when it falls
  from above 0 to 0 or less; the list check stays for a box whose life cannot be read. Played 2026-12-08 11:36: the
  read gave 274743493 (it read `+0x1c10` on the actor, not on its damage component), no `life N -> M` line, so every
  token was still made at the list check (log `triforce_log_round3.txt`). Fixed (compiled, not played): D =
  `[[actor+0x270]+0x2b8]` with D `+0x18` = the actor, as `pot_break` (`notes/ghidra/enemy-damage-actors.md`); the box's
  `MaxLife` is 5 (`Life/LifeParameters/BrokenBox`, read). The token's own data has no appear wait: its AI
  (`Item_Token_Gold.root.ainb`, dumped) has none, its animations are `Rotate_Obj`, `Pose_*`, `Appear_Shop`,
  `Disappear_Common` (read). Not measured: the time from a made token to the token on screen. Logs
  `survivors: props: Obj_BrokenBox_A_01 life N` (first 3), `... life not readable` (once), `... life N -> M (t ...)`.
  Played 2026-12-08 11:54: the life read 5 (works), but no box dropped a token: props went off and on 9 s after the
  start (run number changed, log `triforce_log_round5_fogF.txt` lines 2834, 2857), which clears the watched list; the
  boxes stayed in the world, and the double-box guard made none and watched none. Now (compiled, not played) the guard
  puts the test boxes' places back in the list; the find step finds each by name. Log `... not made again, N watched again`.
  Link climbed onto boxes (the user: the roll turns into a climb, with the interact prompt). The box's shape
  (`Obj_BrokenBox_A_04__Physical`) has presets `Material_Wood_Thick`, `Filter_CameraSight`; the breakable rock
  `Obj_BrokenRock_A_02` has `Wall_NoClamber` (tag `NoClamber`, `Phive/Config/PhiveConfig.byml`, read). As the box pack
  loads, `box_no_climb` (`survivors_loot.c`) renames the string `Filter_CameraSight` to `Wall_NoClamber` (same place,
  shorter; tested offline: the list reads `Material_Wood_Thick`, `Wall_NoClamber`). The box loses the camera-sight
  filter. Not played. Log `survivors: box: its shape's Filter_CameraSight preset renamed Wall_NoClamber`.
- Foliage (2026-12-03): `make_foliage.py` copies the game's own ground foliage (Turf, Undergrowth4, Stone;
  `Foliage/Placement/Scene/LostWood/*.flnt.zs`) from the block of tiles the floor repeats, sets it onto the floor
  (99.47 m) as high over it as it stood over the source ground, repeats it 3 x 3 times (-187.5..187.5), and turns those
  kinds on again in `ResFoliageScene` (strip_extra.py had turned all off). Only instances within -1..+0.75 m of the
  source tiles' ground are kept (`FOL_BELOW`, `FOL_ABOVE`): about 70 % of the undergrowth stood on rocks, logs and
  trunks the floor does not have. Now 37 k undergrowth a block (329 k placed), 2.2 k turf, 0.7 k stones.
  `.flnt` (version 4), read 2026-12-03: 4 m cells (x, y, z bytes less **127**, and a data byte), sorted z, y, x;
  running instance counts; 12-byte instances whose first 3 bytes are x, y, z in the cell (1/256 of 4 m). Verified
  against the tiles' heights: with a bias of 127 the stones sit within 0.25 m of the ground, and no instance is lower
  than that. The first version used 128, and the copies floated 4 m up (seen in play). Moss (1.9 M instances, on trunks
  and rocks) and LowTree / Ornament (another format, with names) are left off.
- Moss leaf size (2026-12-07): fixed in the moss mesh shader (0.115 m x 0.0325 m), not in the file. A swapped shader
  with both x3 gives big, lush tufts (seen in play). Now permanent in Survivors: `vk_shader.cpp` gives the moss programs
  a key of their own there and scales the leaves. Details: `triforceVR\notes\ghidra\terrain.md`, flnt Moss.
- Moss cover (2026-12-07): the game draws at most 4096 moss list entries (a small patch). In Survivors the cull programs
  and the moss task stage are patched to 16384 entries through a renderer buffer (`gpu/vk/survivors_moss_list.h`,
  `vk_draw.cpp` moss_list_binding). The top-down cull distance (foliage word 75) is x8 in Survivors (`vk_draw.cpp`
  survivors_reach). The level's moss file is at 3/4 density (1.33 M tufts, `FOL_MOSS_X=0.65`).
  Seen in play 2026-12-07: moss covers the ground, not very thick but good for now. The first run after a build has a short
  stall while the GPU pipelines are made; the second run uses the cache.
  Full density (2026-12-07, `FOL_MOSS_X=1`, 2.05 M tufts, 15750 listed cells, `triforce-work/moss_full`): seen in play, more
  than one patch but large gaps too; good enough for now. Now in the level stage `gen_v21` (`fol` and `play`); its old moss
  (`FOL_MOSS_X=3 FOL_PATCH_CUT=0.9 FOL_MOSS_REACH=212`, 2135 squares, small dense patches) is in `gen_v21/moss_old_patches`.
  Make it again: `TERRAIN_STAGE=<stage>/ make_dress_foliage.py <out>` with no `FOL_MOSS_*` or `FOL_PATCH_CUT` set (the
  defaults); then `make_lowtree.py <out>/romfs <stage>/dress/` and copy `<out>/romfs/Foliage` into `<stage>/play`.
  Code: `gpu/vk/survivors_moss_list.h`, `vk_draw.cpp`, `vk_shader.cpp`.
  Moss flicker (2026-12-07, fixed): flickered in some runs entered from the Survivors menu. It followed which of the two
  moss lists the draw met first. Cause: `patch_cull` mapped a list to region 1 by Tm +- kSecondList, so a third list (not
  read) also wrote region 1. Fix: buffer words 0 and 1 hold the 2 exact list addresses (`moss_list_binding` in
  `vk_draw.cpp`, `patch_cull` in `survivors_moss_list.h`). Played from the Survivors menu: no flicker (user). The
  diagnostic `moss list check` line is removed. Details: wiki `terrain.md`, "Moss flicker".
  Still open: on the first start after a moss patch change, the moss comes in about 1 to 2 s late (its programs compile;
  wiki `terrain.md`). The second start had the moss at once (cache).
- Grass carpet (2026-12-07): the Lost Woods Turf file is a full-floor carpet (2.13 M placements, 23927 cells,
  `triforce-work/turf_carpet_2026-12-07/turf_carpet.py`; originals in `triforce-work/turf_backup_2026-12-07`), now in the
  mod `survivors-tiletest`. The two turf blade programs are patched in `survivors_moss_list.h` `patch_blade`: list cap
  16384, camera height left out of the blade distance, reach x3 (`kTurfReach`). Seen in play: full grass from above, to
  the top of the screen (user). Details: wiki `terrain.md`, Turf.
- Leftover floating plants (found 2026-12-03, there since strip_extra.py): it had put Inside Ganon's Castle's LowTree
  file and Gerudo Valley's Ornament file in place of Lost Woods' own (big files). Their plants kept their own places:
  Kokiri branches 3.5 m over the floor near the start, Gerudo leaves at x 52, y 94.7. strip_extra.py now moves each
  of their instances 1 km down (the layout is in notes\ghidra\terrain.md's foliage section). Run strip_extra.py before
  make_foliage.py: it turns all foliage kinds off.
- Foliage sits flush (2026-12-03): at the floor plus the relief, never above it (`FOL_SINK` 0.05 m under). Turf
  shadows and the fixed shadow cull are off in ResFoliageScene (`DisableTurfShdw`, `FixedProjShdwCull` false; Hyrule
  Field has neither). To check in play: shadows.
- Floor relief (2026-12-03, `make_variety.py`): the flat floor lit flat. The .hght has no normals (the material layers,
  then the heights), so the floor now carries the source tiles' small bumps: their heights less a 1.5 m blur, x 0.25,
  capped at +-0.3 m, faded to 0 at the wrap seams, box-averaged for the coarse tiles. Saved to
  `triforce-work\LostWood_01.relief.npy` for make_foliage.py. The collision stays flat at 99.47 m. To check in play:
  shading, feet against the ground, LOD edges.
- Island floor (2026-12-03, replaces the flat floor; data made, host code not yet built, not yet seen in play): Lost Woods' 16 detailed tiles (the
  4 x 4 block -125..125) form an island whose whole outer border is flat ground at 108.0 m (every outer edge within
  3 cm), so the island repeats every 250 m with no height gap; only 3 tiles (0C, 32, 33) are flat on all four edges.
  The 2 x 2 block make_variety.py used (0F, 1A, 25, 30) is the inner hollow, with edges up to 17 m off: the cause of
  the old wrap gaps. Relief taken from the old ground (tried the same day) showed the removed cliffs.
  - `make_island.py`: the 85 tiles from the island, real heights and materials (no rock remap), each 62.5 m tile its
    source's bakes, 125 m tiles the map's own 125 m tile at that place, 250/500 m the plain tile's; tile records'
    lowest/highest (+0x9c) set; plain-grass strips at the wrap seams (materials only); 4 blocker spots; the ground
    table `triforce-game\survivors_ground_LostWood_01.bin` (1024 x 1024, rows z, -125 + (j + 0.5) x 250 / 1024).
  - `make_island_collision.py`: the map's own ground mesh, 3 x 3 copies every 250 m from -375, sections beyond
    -270..270 dropped (3399 sections, 16 MB raw; the game's is 2.9 MB). Its points match the table (median 0.00 m,
    1 % / 99 % -1.3 / +1.2 m on cliff faces). The flat one is kept as `triforce-work\LostWood_Child_X0_Z0.flat.bphsc.zs`.
  - `make_foliage.py` with `FOL_ISLAND=1`: the island's ground foliage at its own heights, every 250 m.
  - Host: `survivors_ground.c` reads the table (setting `ground=`); enemies (spawn, waves), pots and chests try 8
    places on their ring for one within 3 m of Link's ground (`SV_GROUND_REACH`), props go on the ground anywhere.
    The start points sit on the table's ground within 0.03 m. Settings: `scroll_tile=250`.
  - Order: `strip_extra.py LostWood LostWood_Child`, `make_island.py`, `make_island_collision.py`,
    `FOL_ISLAND=1 make_foliage.py`.
- Map props (2026-12-05, data only, not yet seen in play): `make_props.py` (triforce-tools `survivors_tiles`) adds Lost
  Woods' own low Land_ props to the mod's `LostWood_Child_Dynamic` Banc: a seeded scatter (`PROP_SEED`, `PROP_CLUSTERS`
  150 a period) of clusters (mushrooms, ferns, roots, a rock or stump with mushrooms, ground patches), on the ground table,
  upright, none on slopes over 0.45 or within 6 m of a StartPos, copied every 250 m within `PROP_REACH` 240 m: 1779
  actors, plus the map's insects and floating motes. No Phive placement ID, so no collision (the 44 rocks too). Nothing
  over about 1.5 m. Read 2026-12-05: in the real map only about 200 of its 2000 props stand upright on our ground; the
  rest sit on the cliff props `strip_banc.py` removed. Backup of the file before it: `triforce-work\LostWood_Child_Dynamic.noprops.bcett.byml.zs`;
  `PROP_NONE=1` puts it back.
- Wall ivy and moss models, measured 2026-12-05 (read from the meshes with `floor_mesh.load`; not drawn in the game, no light test): flat cards that
  hang from their top edge (origin at top centre, metres w x h x thick): `Land_Zora_WindIvy_A_02` 2.85 x 7.0 x 0.04, `_03` 2.85 x 8.05 x 0.08 (normal +z);
  `Land_IvyClimbable_A_01` patch 3.7 x 3.0 x 0.5 (the map stacks two); `_02` is an L: 0.75 m over the top lip, 2.3 m down; `Land_Kokiri_Vine_A_03` 3.3 x 15 x 1.6 (scale 0.5).
  Top edge: `Land_SacredForest_MossDetailParts_A_01/_02` 3.2 x 0.4 x 0.6 to 0.8. Not for a wall (guess, from the shapes): `Land_LostWood_TillandsiaUsneoides_A_01`
  is one 21 m curved stem; `Land_LostWood_ProceduralIvy_*` are thin branch meshes made for single cliffs; Cliff_* pieces are rock. No Hash of any of these has
  a light map in `LostWood_Child_G_*` (only the Kokiri/LostWood cliffs, the Tillandsia and RockMossy do). Details: `.superpowers/sdd/2026-12-05-lost-woods-dressing/task-4-report.md`.
- Real-style dressing (2026-12-05, not yet seen in play): the 12-05 test of `light_probe_test.py` was rejected by the user ("rocks all
  look bad", the ivy panels "totally wrong"). Read from the real map: its walls are `Land_Kokiri_Cliff_E_10/_11` (and E_06, E_07,
  `Land_LostWood_Cliff_A_01`) rock models, about 185, each about 20 m wide, front face local +z; its ground uses the same 3 materials as ours.
  `make_dress_real.py` (triforce-tools `survivors_tiles`) lines our walls with those models (front face 0.25 m in front of the terrain at
  every height, front top 0.3 m over the plateau, none reaching over 1.5 m into the floor: 86 % of wall texels), puts rock, root, fern and
  mushroom clusters at the wall foot and a few mossy slabs and ground patches 3 to 11 m out, copied every 250 m within `DR_REACH` 230:
  3166 actors (the real map has 2812). Each new actor gets a copy of its source's light map entry (`notes\ghidra\baked-light.md`).
  Then (user, 2026-12-05: keep the ground, build the walls as the game does; `notes\ghidra\rock-walls.md`): each wall rock turns up to
  0.45 rad from the wall, its top 0 to 2 m over the plateau; 12 % of rocks on walls over 10 m get a second rock 4 to 7 m behind, 2 to 4 m
  higher; 30 % get a `Cliff_F_11` ledge at the foot; half get a moss slab or tilted boulder on their top; foot boulders tilt up to 0.5 rad,
  `Cliff_G` slabs lie with their top at the floor. 245 wall rocks a period, 88 % of wall texels covered, 3335 actors. Copy of the first
  version: session scratch `make_dress_real.v1.py`.
  `DR_NONE=1` puts the base Banc back and removes the light tables. Preview: `triforce-game\survivors_dress_real.png`.
  Played 2026-12-05 (user): better, but most rocks lit wrong, some show a see-through edge, and no collision. Changes (2026-12-06,
  **not played**): light entries go in the cell the copy stands in (`baked-light.md`); each wall rock sinks until all its open edges
  are under the ground (up to 14 m under the floor; `rock-walls.md`, "open shells"); no stacked rocks. 497 wall rocks a period,
  72 % of wall texels covered, 4244 actors (cap now 4300; frame rate not measured). Collision: the script writes the highest rock
  surface a metre (`triforce-work\dress_real_rocktop.npz`) and `make_gen_collision.py` raises its heights to it (`GC_ROCKS`,
  `GC_OUT`); without rocks it gives the same bytes as before. `make_collision.py` now reads the newer `hktag.py` items.
  Played 2026-12-06 (user): rocks still unlit ("no light"), so the light entry copied into the right cell does not light them;
  most rocks without collision; Link fell through 5 times (log `survivors: pit:` at x -9.5..-1.4, z 8.6..16.7, ground 95),
  each where the raised collision stood 4 to 12 m over the floor (rock top grid, widened by 1 m). The pit puts Link back at the
  ground table's height, under the raised collision, so he fell again. Raised collision taken out of the mod (12-03 file back).
  Rock collision, second try (2026-12-06, **not played**): `make_dress_real.py` rasterises the walls', ledges' and rocks' own
  triangles onto the ground table's grid and writes `survivors_ground_LostWood_01.rocks.bin` (SVGR, same grid): the ground, raised
  to the rock's top where rock stands over it, 0.5 m inside the rock's outline (`ROCK_EDGE`; 5.3 % of texels).
  `make_gen_collision.py` with `GC_ROCKS=<that file>` builds the collision from it. Checked against the rocks: 0.5 m in front of a
  visible rock the collision is floor at 95 %, 0.5 m inside it is raised at 92 %. Host (`survivors_ground.c`): the file beside
  the ground table is read with it; `survivors_on_rock` (raised over 1 m), `survivors_clear_of_rock` (nearest clear spot within
  20 m); the pit and the arrival put Link there, and `survivors_ground_place` refuses a place under a rock.
- Forest dressing, low plateau (2026-12-06): `gen_level.py` plateau 103 m, floor 100 m (walls 3 to 5.4 m; 102 m left 95.7 %
  of the plateau walkable, so it was put back to 103). Light: over about 2600 light entries in a scene most props show dark
  (wiki `baked-light.md`, "Light-entry count limit"); `make_dress_real.py` asserts `MAX_LIT` 2590. Stage `dress_v4_play`:
  70 wall rocks, 232 trees (`TREES`, 3 to 12 m back from a wall top), 1955 light entries, `add_life.py` insects and mist,
  `make_lowtree.py` Lost Woods' LowTree and Ornament foliage on our ground. User: "a lot closer"; branches stood on the
  ground like trees, and things stood in the middle of the paths. Stage `dress_v5_play` (built, **not played**): branches are
  a canopy 4 to 24 m over the plateau and its edge; floor rocks only 1 to 4 m from a wall foot (`FLOOR_DIST`); no
  Undergrowth4 or Stone foliage on open floor. Load: `triforce-tools\light_test_load.ps1 -Stage <dir>`, `-Restore` after.
- Forest mood (2026-12-07, stage `gen_v22`, **not played**, checked by reading the written files back only): the overlay
  `gen_v22\play\` holds 183 files, 58.8 MB, at romfs paths, with no Turf. Four parts. Fog: `make_fog.py`, variant A (palette
  `LostWood` fog 1 `UseHeightMap` false, `EHFYOffset` 100), and the mist Banc (`Presence` removed on 68 DryIceHint actors). Floor
  light: `make_floor_light.py` with `FL_DAPPLE=1 FL_EDGE=1 FL_SHAFT=1` (170 `bake_gi` tiles). Props: `trim_props.py` with
  `TRIM_KEEP="Land_Kokiri_GroundDetailPartsB,Land_Kokiri_FieldProp_A_29,Land_Kokiri_Lycopodium_A_01"` (2701 -> 1962 actors, 1759 ->
  1020 light entries, no tree). Plants: `make_lowtree.py` with `LT_EDGE=1 LT_CANOPY=1 LT_FLOOR_SHARE=0.4` and
  `dim_plateau_moss.py` with `FOL_PLATEAU_DARK=1`. Fog variants in `gen_v22\fog_variants\`: A (in `play\`); B puts
  `HeightMapParam` back (**kill-zone suspect**); C is A with fog density 2; `mist\` is the Banc fix, already in `play\`. The fog
  palette pack is read once at boot and a survivors-* mod file is served only while `survivors_playing()` is 1 (`host/mods.c`
  `find`; wiki `chamber-hub.md`): so the fog shows only in the test load (`TRIFORCE_SURVIVORS_ANYWHERE=1`), not from the
  Survivors menu (**read**, not tested). Permanent fog needs host code at the pack's unpack, as `survivors_hub_palette_seen`
  does for the Chamber. Permanent fog (2026-12-08, **not built, not tested**): `host\mods.c` `find` serves a
  survivors-* mod's palette pack at boot too; the pack adds an own palette `SurvivorsLostWood` (the game's stay as they are)
  and the mod's `WorldMgr\WorldParam\LostWood_Child` names it; when the game reads that file is not known (`env-fog.md`).
  Not known: why the 21 `2DVolumePrtFx` show nothing; whether the dapple, canopy and plants look right
  from the camera. Load (written, **not run**): `powershell -NoProfile -ExecutionPolicy Bypass -File
  D:\Games\Emulators\triforce-work\gen_v22\load_stage.ps1`, `-Restore` after (its own backup `triforce-work\gen_v22_mod_backup`;
  do not run `light_test_load.ps1 -Restore`: its old backup would undo the Turf carpet). See `gen_v22\README.txt`,
  `docs\survivors-zones.md` and `.superpowers\sdd\2026-12-07-lost-woods-mood\` (plan, task reports).
- Layout with more paths (2026-12-08, user: no large areas with one way in, no wide open areas; the narrow first try,
  rooms 7 to 11 m, was rejected: "tiny circles and corridors"; wanted: the old layout, more paths between rooms, rooms a
  little smaller; previews only, **not built, not played**): `gen_level.py` rooms 12 to 17 m radius (15 to 19 rooms, 42 m
  apart), paths 8 to 12 m wide, every room 3 paths at least (`GEN_MIN_DEG`); the old 26 m start room is two 15 m rooms on
  the start points joined by a path. Shapes (2026-12-08, user: "more curved and natural", not circles and
  straight lines): each path is a curve (a cubic bend up to `GEN_BEND` 0.3 of its length sideways, plus a 1.5 to 4 m
  wander), its width swelling and narrowing by 25 %; 5 curves are tried and the one least beside the others is cut. Each
  room is a 0.7 r disc and 3 to 5 lobes. Then every edge is pushed up to `GEN_WARP` 2.5 m by smooth noise (14 m waves).
  Old script before the curves: `gen_level.py.before-curves`. Thick walls (2026-12-08, user: "close more of the gaps", no large places Link cannot
  reach): after the paths, while any wall texel is over `GEN_WALL_MAX` 16 m from the floor, a short curved path is cut
  through the thickest point, along the direction with floor closest on both sides (24 directions, up to 120 m each way);
  a seed with a thicker wall left fails. Seeds 1 to 10 now add 13 to 18 such paths; floor 50 to 54 % of the square. Old
  script before this: `gen_level.py.before-fill`. A path runs "beside" another one where less than `SEP` 3 m of wall parts them;
  an extra loop path still over `RUN_MAX` 15 m beside one is dropped if the map stays
  endless (this stops the old merged middle). New checks (seed fails, nothing written): no floor wider than 2 x
  `GEN_OPEN_MAX` (42 m); every area over 2 x `GEN_WIDE_R` (15 m) across and `GEN_BIG_AREA` 250 m2 has 2 openings at least;
  no area over `GEN_AREA_MAX` 2200 m2. With the thick-wall paths, seeds 1 to 10: 1, 2, 3, 6, 7, 9, 10 pass; 4, 5, 8 fail
  (one area 2677 to 4886 m2; seed 8 also one stuck region). Old layout: 43 % floor. Needs scipy, which is in the user site: run without `-I`. Old script:
  `triforce-tools\survivors_tiles\gen_level.py.before-narrow`. Old against curved: `triforce-work\gen_curved_seed1_old_new.png`; curved against thick-wall paths: `triforce-work\gen_filled_seed1.png`.
- Stage `gen_v23` (2026-12-08, the layout above, seed 1; **not loaded by me, not played**). A failing seed now moves on to
  the next (up to 50; `--no-next` stops instead). How `gen_v20`/`gen_v21` were dressed is not written down, and
  `make_dress_real.py` with its defaults does not give `gen_v21` again (on its ground: 6524 actors, over `DR_MAX` 4300).
  Made, all with `TERRAIN_STAGE=triforce-work/gen_v23/`: `gen_level.py 1`; `make_floor_light.py` with `FL_DAPPLE=1
  FL_EDGE=1 FL_SHAFT=1`; `make_dress_real.py` with `DR_GAP=12 DR_FLOOR_N=30 DR_OUT=<stage>/dress/ DR_ROCKS=<stage>/dress/
  survivors_ground_LostWood_01.rocks.bin` (defaults on this layout: 3761 actors a period, 11907 light entries; gap 6:
  5121; gap 10: 3187; gap 12: 3117 actors, 2429 light entries of `MAX_LIT` 2590); `add_life.py <stage>/dress` (+221,
  3338 actors); `make_gen_collision.py` with `GC_ROCKS=<that rocks.bin> GC_OUT=<stage>/play/`; `make_dress_foliage.py
  <stage>/fol` with `FOL_MOSS_REACH=212` (with 250: 20486 listed moss cells, over the renderer's 16384; 212 gives 14566);
  `turf_carpet.py <fol Turf> <play Turf> 8.5` (8.5 is the density of the old carpet: on `gen_v21`'s ground it gives its
  2,132,100 placements exactly); `make_lowtree.py <stage>/play <stage>/play/` with `LT_EDGE=1 LT_CANOPY=1
  LT_FLOOR_SHARE=0.4`. The scroll moves Link back past 0.75 tile (187 m), so `DR_REACH` stays 230.
  Then the mood session ran on it: `trim_props.py` with `TRIM_KEEP` = gen_v22's 3 kinds + the 10 solid rock kinds
  (3338 -> 2749 actors, 2429 -> 1840 light entries; removed 126 trees not 3 m behind a wall top, 441 Cliff_E_07/E_06 all
  "buried": no vertex over 0.2 m above the ground, so no rock floor from them; 22 Ground_B), Presence off on the 63
  DryIceHint, `dim_plateau_moss.py FOL_PLATEAU_DARK=1`. Fog in its own overlay `triforce-work\gen_v23_fog`. Load order:
  `gen_v22\load_stage.ps1 -Restore`, `gen_v23\load_stage.ps1`, `gen_v23_fog\load_fog.ps1`; undo in reverse. Base loader: `triforce-work\gen_v23\load_stage.ps1` (`play\` into the mod,
  `root\` ground table, rock file and seams into triforce-game; `-Restore` undoes from `triforce-work\gen_v23_mod_backup`).
  Played 2026-12-08, round 10 (user): fog good (variant K, kept); floor boulders "way to bright and poorly lit"; no trees or big
  plants seen on the cliffs; rock collision pushed Link through the floor once. Read: 565 big boulders stood on FOOT/FLOOR, each with a
  light entry; all 126 Banc trees stood on FOOT/FLOOR (`DR_TOP_TREES` 0) and the trim removes those; 90 % of the 4566 canopy branches
  stood 8 m or more from the open floor. Changes (**not played**): `trim_props.py` run with gen_v22's 3 kinds only in `TRIM_KEEP`
  (3338 -> 2184 actors, 1275 light entries; no boulder left on FOOT/FLOOR); `make_lowtree.py` with the new `LT_CANOPY_NEAR=1
  LT_CANOPY_LO=2 LT_CANOPY_SPAN=6 LT_NEAR_FULL=6 LT_NEAR_FADE=5 LT_NEAR_MIN_W=0.03 LT_CANOPY_ROOTED=0.35` (branches weighted to within 6 m of the open floor, 35 % stand rooted on the cliff top as trees; 3392 of 4566 within 8 m, before 466;
  the keep-out 0.5 x height still holds; old script `make_lowtree.py.before-near`). Rock collision (`rocks.bin`, Phive) must be remade
  from the actors left: the layout session's part. Wiki: `baked-light.md`, "Stage gen_v23, round 10".
  Played 2026-12-08, round 11 (user): rooted trees on the cliff tops good; hanging branches "literally just branches"; some rocks
  not lit, some poor kinds (a long curved edge rock). Round 12 (**not played**): boulders back on the floor (`TRIM_KEEP` 8 boulder
  kinds), `TRIM_DROP=Land_Kokiri_Cliff_G_01,Land_Kokiri_Cliff_G_02,Land_LostWood_Cliff_A_01` (removed on FOOT/FLOOR; 2546 actors,
  1637 light entries); `make_rock_light.py` with `RL_GAIN=2.5` (rock patches at 2.5 x the real map's mean, the dressing wrote 10 x);
  `LT_CANOPY_ROOTED=1` (every branch stands rooted); `thin_cliff_turf.py` 0.35 (grass on PLATEAU/EDGE/WALL at 35 %);
  `make_fog.py FOG_CLIFF_DROP=0.15` (fog over the cliffs about 35 % of the floor's). For the Graphics menu's Foliage thickness:
  `make_foliage_levels.py STAGE` writes `play\_foliage_med|_low|_none` (66 %, 33 %, none; run it last). Wiki:
  `floor-fog-2dvolume.md` "Sparse fog and grass on the cliffs", `terrain.md` "Foliage thickness levels".
- New map each start (2026-12-08, user: "the game should pick a new map each run"; **not built, not played**). The maps are
  made on the PC, not in the game: the game picks one ready map folder at random at each start (not the last start's).
  Game: `host/mods.c` `survivors_map_pick` reads `<game>\Hyrule Survivors\maps\<map>\romfs` (folders starting `_` skipped), puts
  that map's files over the survivors-* mods' files, writes `maps\last.txt`, logs `mods: Survivors map <name> of
  <n>`. `host/survivors_ground.c` `survivors_map_file`: the ground table, `.rocks.bin` and the seam file (`ground=`,
  `prop_seams=`) are read from the picked map folder when it has them. A new map needs a new start of the game (the
  pack and the mod table are read at boot). Maps: `triforce-tools\survivors_tiles\make_map_pool.sh POOL FIRST_SEED COUNT`
  (Git Bash; about 5 min a map, 130 MB): the gen_v23 recipe after round 10 for each seed: `gen_level.py`, floor light,
  `make_dress_real.py` (`DR_GAP` 12, then 14, 16, 18, 20 until the light entries fit `MAX_LIT`; seed 2 needs 14),
  `add_life.py`, `make_rock_light.py`, foliage + turf 8.5, `trim_props.py` (`TRIM_KEEP` gen_v22's 3 kinds + the 10 solid rock kinds: the user wants the floor rocks back, dark
  and mossy, 2026-12-08), mist,
  then the rock floor and Phive collision from the trimmed actors (new `make_dress_real.py DR_ROCKS_FROM=<Banc>`:
  only the rocks in that list), `make_lowtree.py` (round 10 canopy settings; no `.rocks.bin` in the stage, as for gen_v23),
  `dim_plateau_moss.py`, `make_fog.py FOG_TEST=H` height map. Check: seed 1 from the script = `gen_v23\play` file by
  file except the Phive collision (from the new rock floor); every map has the
  same 534 file names (gen_v23's + the fog height map). The fog's layout-free files (pack, WorldParam,
  GameBancParam, Static Banc) stay in the mod from `gen_v23_fog`. Pool: `triforce-work\map_pool\seed<N>`; into the game:
  `triforce-tools\survivors_tiles\install_map_pool.ps1` (`-Remove` takes it out: the mod's map again).
  State 13:55: `map_pool\seed1`, `seed2` were made with the 3-kind trim, so they lack the floor rocks: make them again
  before installing. gen_v23's rocks.bin and Phive were remade from its 2749-actor Banc (`DR_ROCKS_FROM`); old ones in
  `gen_v23\collision_before_1352`. The round 10 fall through the floor (-4.1, 62.8): cause not found.
- Minimum land and path size (2026-12-08, user: "we need a larger minimum size for plateau and corridors"; **not built,
  not played**). `gen_level.py` after the edge noise: `GEN_PLATEAU_MIN` 8 m (land), `GEN_PATH_MIN` 6 m (paths),
  `GEN_CORNER_MAX` 30 m2. Loop: thin land under 30 m2 becomes floor, larger thin land grows thicker; floor slivers
  become land; narrow passes (narrow floor joining 2 wide parts) are cut wider; floor cut off from the start becomes
  land; then the thick-wall fill runs again. New checks: largest thin land and narrow pass piece under `LEFT_MAX` 6 m2,
  and the thickest wall measured again after this step. Seeds 1-4 pass, seed 5 fails (an area of 2324 m2). Floor
  42-47 % (was 52-58 %). Fixed on the way: `pmorph`'s wrap pad was too thin for an opening (2 disc widths needed).
  Backup before the refill loop: none in the repo; the old file is `gen_level.py.before-min-size`.
  Fall diagnostic: `scroll_fell` now logs `survivors: pit trail` lines, Link's places every 50 ms for 3.2 s before
  the rescue, with the ground table height and on rock/on floor. Not built yet.
  Stage `triforce-work\gen_v24` (16:00): this layout, seed 1, made by `make_map_pool.sh` with the dressing session's
  round 12 settings (TRIM_DROP Cliff_G_01/02 and LostWood_Cliff_A_01, RL_GAIN 2.5, LT_CANOPY_ROOTED 1, thin_cliff_turf
  0.35, FOG_CLIFF_DROP 0.15, make_foliage_levels). Its play\ holds the fog Tex. Load: gen_v23_fog -Restore, gen_v23
  -Restore, `gen_v24\load_stage.ps1`. The map pool's seed1/seed2 from 13:55 are the old layout.
- Soft rock ledges (2026-12-08, round 13; user on gen_v24: "zigzag floor patterns", "whatever pulls the geometry up
  needs to do it less harshly", "more like rock with staggered patterns"; **not played**). Cause: `gen_level.py` raised
  each wall 4.5 m within about 0.5 m (`WALL` 8 m per m); the 1 m collision grid made such steps into ramps (Link walked
  into cliffs). Now `GEN_TIERS` 3 ledges, each rising over `GEN_TIER_W` 0.5 m, `GEN_TIER_GAP` 1.0 m apart, each edge
  wandering `GEN_TIER_WANDER` 1.2 m on its own noise (`GEN_TIER_WAVE` 7 m) and each ledge's height share changing along
  the wall; distance to the floor is now exact (`distance_transform_edt`, was 8-way steps); `GEN_WALL_SMOOTH` 0.3 m
  blur on land. `survivors_ground_LostWood_01.walls.bin` = the ground plus the missing part of the old steep rise;
  `make_gen_collision.py GC_WALLS` takes the higher of it and the rock floor, so the walls stop Link. The walk test
  now uses that collision shape: 25.7 % of land walkable onto for seed 1 (gen_v24: 29 %). Old file:
  `gen_level.py.before-soft-walls`. The 4 pool maps with the hard walls: `triforce-work\map_pool_v24_jagged`.
- Edge spikes and stair edges (2026-12-08, round 14; user on gen_v25: "STILL MAKING JAGGED UGLY CORNERS", dots along
  every land edge, vertical ribs on cliffs; stage `gen_v26`, **not played**). Causes, measured on gen_v25: (1) hill height
  used the raw texel distance, so land texels beside the floor stood 0.1 to 0.37 m over it, following the texel mask's
  staircase (jumps up to 3.06 m between points 0.244 m apart); (2) `terrain_lib.write_tiles` point-sampled the 125, 250
  and 500 m tiles (every 2nd, 4th, 8th texel): a 0.5 m ledge rise became stairs; with `terrain_center=2` Link walks up
  to 187 m from the centre, so near him the game can draw those tiles (`notes\ghidra\terrain.md`). Fixes: hills and
  ledges fade to 0 at the floor edge (smoothed distance, `smooth_in`); ledges rise over 1.5 m (`GEN_TIER_W`), 2.2 m apart,
  wander 0.8 m, never overlap, height shares half even; coarse tiles get Gaussian-blended heights and materials
  (`terrain_lib.lod_arrays`). New checks fail a seed: land beside the floor over 0.03 m (`GEN_EDGE_STEP_MAX`), a jump
  over 1.1 m (`GEN_JUMP_MAX`). Seed 1: edge step 0.019 m, largest jump 0.88 m. Collision walls: the walls table was
  wrong (a later line reused the name `steep`, so it was at most 1 m over the ground); now the steep wall starts 0.3 m
  from the floor with at least 6 m rise per m; high ground over 3 m reachable in the walk test: 0 % (57 % before the
  fixes). Also new per map: `survivors_ground_LostWood_01.floor.bin` (1 floor, 0 land, for the chest walk map),
  `DR_TOP_P=0` (no boulders on cliff tops), `flat_rock_light.py` step. Not tested: `terrain_lod_scale=16` to keep
  fine tiles near Link. Old pool: `triforce-work\map_pool_v25_stairs`.
- Map 1 rounds 16 to 22 (2026-12-08, stages `gen_v28`, `gen_v30`, `gen_v31`; **gen_v31 not played**). Dark floor: the floor
  light lights all ground over 101 m as cliff top (`make_floor_light.py` FLOOR_TOP); parts of the floor were over 101 m, so it is now
  capped at 100.8 m (`gen_level.py` FLOOR_TOP, smooth tanh knee from 100.3). Dark cliff tops: `FL_EDGE=1` cut their
  light to 8 % (median 34 against 94 on the floor) and `FOL_PLATEAU_DARK=1` cut cliff-top moss light 252 to 135; both are
  now 0 in `make_map_pool.sh`. Fog: `stage_fog.py` (graphics session) runs in the pool script. Fall through (round 22,
  log `pit: Link fell through at 28.1 .. 23.0` 109 times): `walls.bin` stood up to 3 m over the visible ledges (there
  102.95 visible, 106.04 collision); the pit code puts Link at visible + 0.5 m, inside that block, so he fell again. The
  same block made low ledges block and pushed Link 3 m sideways in one frame. User's choice: collision follows the
  visible edges, with a steep wall near the top. Now collision = visible ground; one low ledge, then a visible rise of
  4 m per m (`GEN_TOP_WALL`) from 2 m in (`GEN_TOP_AT`), done before 4 m (half the thinnest land, 8 m); rounding only over
  5 m (`GEN_ROUND_FROM`); rock humps from 4.5 m in. The old path walk test missed climbs along a face (it checked only the
  height change along the path); new check: texels with a slope over `GEN_CLIFF_WALK` (2.0 m per m; Link slid at 1.38)
  block, cliff tops in the start's region must be 0 % (gen_v31 seed 1: 0 %; the old ledges fail it at 95 %).
- Prop trim rules from rounds 16 to 19 (2026-12-08, dressing session; `triforce-tools\survivors_tiles\trim_props.py`, all
  three before `TRIM_KEEP`, all in every `make_map_pool.sh` run by default). (1) Floats: a prop goes when over 30 % of its
  footprint has its underside more than 1 m above the ground (`TRIM_FLOAT`; user on gen_v25: a flat slab out of a cliff
  side, in the air). (2) A kind with "ground" in its name goes on a cliff top or face (zones PLATEAU, EDGE, WALL); on the
  floor and at the cliff bottom it stays (user: "its fine to use ground tile ON THE GROUND"). (3) A kind with Rock, Cliff
  or Stone in its name goes when it stands on PLATEAU, EDGE or WALL or shows over a cliff top (`TRIM_CLIFF_ROCKS=0` turns
  it off; user: "we should only ever use shribs grass and tress on the cliff edges. not rocks", "bottom of the cliff is
  obviusly fine, but not above ground level"). Rule 3 removes the cliff wall pieces (`Cliff_E_*`) too: on gen_v28 it took
  206 of 1103 actors. Stage `gen_v30` was made with it: 188 rocks left, all on FOOT or FLOOR, none over a cliff top, the
  tallest 1.8 m above its ground (read back). How the bare cliff faces look in play: not written down by this session.
  Wiki: `notes\ghidra\prop-trim-rules.md`, `baked-light.md` "Rocks that hang in the air".
- Rock light, rounds 16 to 18 (2026-12-08, rock light session). Each copied rock took a real rock's light-map rectangle with
  that rock's old shadows: black faces, every rock different. `triforce-tools\survivors_tiles\flat_rock_light.py` (in
  `make_map_pool.sh` after `trim_props.py`) gives every Rock, Cliff and GroundDetailParts entry one shared patch: light
  from above (the `un3` direction texture, which holds world directions), moss-green colour. Round 16 (no direction):
  "equally dark but not well lit". Round 17/18: "most other rocks looks good", a few still dark. Done for them: the
  run-time `Obj_BrokenRock_A_01` taken out of `prop_kinds` (round 18 still had a dark rock without it), and the
  `GroundDetailPartsB` moss mounds (59 % of copies part black) put on the patch (**not played**).
  Details and values: `survivors-zones.md`, "What Lost Woods taught"; wiki `baked-light.md` "Flat rock light, round 16" and after.
- The user's approved dressing models (2026-12-08, picked on the asset gallery pages): one list a zone,
  `triforce-work\asset_gallery\<zone>\dressing_keep.json` (Forests 154, DeathMountain 85, Zora 149, Well 107, HyruleField
  203, Desert 66; counts from the gallery session). Where they go and how many is not decided. Wiki:
  `notes\ghidra\dressing-picks.md`.
- No pit respawn (2026-12-03, not yet seen in play): `hos_sv_pit_test` stops the game's pit test on the tiled map;
  `scroll_fell` lifts Link if he is 10 m under the ground. Notes: `notes\ghidra\link-pit-respawn.md`. Log `survivors: pit:`.
- Link lands on arrival (2026-12-05, not yet seen in play): `scroll_land` (`host/survivors_scroll.c`) puts Link on the
  ground table's height for 4 s after a run starts, the tiled map is entered or he moves over 20 m at once, instead of
  dropping from the save's height. Only where a ground table answers (not the Chamber). Log `survivors: land:`.
- Enclosed level (2026-12-09, compiled with `clang -fsyntax-only -Wall`, not built, not played): the user asked for an
  enclosed area in place of the infinite scroll, because the scroll still gave many edge faults. Off by default
  (`arena_half=0`): the user wants no invisible walls, so the stage itself gets a closed wall ring first (Lost Woods:
  its stage to be rebuilt), then `arena_half=` (or `<map>:arena_half=`) is set to that ring's inner foot. It makes a
  square round the middle of the ground table (x, z 0 on all six levels: every table is -125 to 125 m). A map with
  `<map>:scroll_tile=0` (Death Mountain: its stage's own wall at the table's edge, its Goron ring at 116-124 m) has no
  arena unless it sets `<map>:arena_half=`; the old no-wrap path is kept for it. With the arena:
  - No scroll: `survivors_map_scroll_tile` returns 0, so `survivors_scroll_tick` moves nothing and the renderer gets
    tile 0. `survivors_map_bounded` is 1, so nothing is placed off the table.
  - Link: `survivors_arena_stick` (`host/survivors_move.c`) takes away the part of the left stick that points out once
    he is 1 m from the edge, so he walks along it. `scroll_edge` (`host/survivors_scroll.c`) puts him 1 m inside if a
    hit or a roll takes him 0.25 m past it. Log `survivors: edge:`.
  - Placed things: `survivors_ground_place` (`host/survivors_ground.c`) moves a place past the edge to 1.5 m inside
    and returns 0, so spawns, waves, pots and the chase try again, and their last try is inside. Scattered and seam
    props past the edge are not made (`survivors_props.c`).
  - Chests: the `chest_start` chests go to opposite ends (2 chests: 180 degrees apart, from a random angle), 87 % of
    the way from the middle to the edge (100 m), on the walkable cell nearest that point (`chest_arena_pick`, from
    `survivors_walk_map`). Log `survivors: chest: arena end`.
  - The edge is not seen yet: past it the floor goes on. The level tools must add a rock ring on the edge
    (115 m from the middle) so it shows. Not done: other sessions own those tools.
  - Enemies are not held in: they follow Link, and the chase brings far ones back inside.
- Infinite scroll (`host/survivors_scroll.c`, `scroll_tile` and `scroll_map` in the settings): past 0.75 tile from the middle
  Link, the enemies, items and shots near him move back by whole tiles. 4 scrolls in one 75 s walk, no crash, no death.
  The user sees grass and objects go off and on now and then in Lost Woods, as if textures and lights load again (2026-12-07).
  Not a stop: the 17:44 run's log (scrolls at 2:10, 3:02, 4:40) shows frame rate 59 to 60, at most 2 frames over 40 ms
  in the 5 s after a scroll, about 1 new texture a frame as before, no long compile.
  Found in that log: every scroll is a 250 m camera move in one frame, and DLSS threw its picture history away each time
  ("vk: NVIDIA DLSS: frame N: a camera cut (moved 250.00 m ...)"). Fix written 2026-12-07, compiled, **not played**: the
  host tells the renderer the tile (`survivors_scroll_tile`, API 35); a camera move of whole tiles in x and z
  (`framegen_rows.h` `scroll_jump`) is no cut, and the frame before's camera is moved by the tiles for the picture's
  reprojection (`vk_temporal.cpp`, FSR 3.1's `vk_fsr3_inputs.cpp`). The log then says "a Survivors scroll ...: the history
  kept". Played 2026-12-07 evening: all 3 scrolls in the log say "the history kept", no camera cut at a scroll; the user
  still sees the flash at each scroll. So the DLSS reset was not all of it. Light probe files
  (`Bake/Probe/Scene/LostWood_Child/X0_Y*_Z3_0`) loaded at the first scroll only. The game has its own camera cut test
  (wiki `camera-view-render.md`, `main+0x4c63e0`); whether it fires at a scroll is not known (its distance limit was not
  found in the code). Diagnosis written, not built: `gpu/vk/scroll_watch.h` logs, for 4 presents before and 45 after each
  of the first 8 scrolls, draws and dispatches a present, draws an occlusion count left out, and the programs that drew
  less ("vk: scroll watch"); `survivors_scroll_camera` logs the game camera's eye for 1 s after each of the first 6
  ("survivors: scroll camera").
  Read in 2 runs (2026-12-07 21:38 and 21:45 logs): the game's own camera (controller `+0xe8`) stays at the old place for
  the first update after a scroll and gets back to Link over 3 to 4 updates (eye 248, 65, 12, 0.6 m off). The same 6 draw
  programs and 2 dispatch programs (`46c14f8ee79c5349`, `507e946d64f2d55e`, `280c3c62573c87cf`, `310e017268637a16`;
  dispatches `7de16ed13c97bf37`, `6aa82471d089176d`) draw nothing for 11 to 14 presents in both runs, then come back;
  dispatch `7fb53ed102dd9908` drops to a third for 2 to 5 presents; `400655db8f12d0bc` comes back over 45 presents. No
  grass or moss program (wiki `terrain.md`) is in the list. Draws left out by our occlusion test: none more than before.
  In the 21:45 run, the fine light probes (level 0) of the 3 blocks at Z3 loaded right after the scroll (first visit
  only; the 21:38 run's scroll loaded none and flashed too).
  Tried and taken out (2026-12-08): `snap_start` put the game camera on Link's side of the scroll at once through the
  controller's one-update overrides (`+0x180` eye, `+0x198` look-at, wiki `camera-view-render.md`). Played once (log
  `triforce-work\logs\triforce_log_1048_round2_b.txt`, 1 scroll): the view was at the new place from the first update,
  and the same group still drew nothing (`46c14f8ee79c5349` 12 presents, `7de16ed13c97bf37` and `6aa82471d089176d` 8),
  so the camera's delay is not what drops it. Two faults of the try: one update after the scroll
  `survivors_link_pos` still held Link's old place (written by `oot_topdown_note`), so the view went back 250 m for one
  update; and the game's own eye never came within 1 m, so the hold ended after 60 updates 2.1 m off. New in that run:
  draw `5fbaa372e5b10593` (108 a present) and dispatches `6f010f268399d2f3`, `372ac1b4e29f8483` (24) drew nothing 2
  presents in every 8 for all 45 presents after the scroll; not in the earlier runs, cause not found (the try may be it).
  Draws `01e1d6923f6a017b`, `5448b3ec82283517` dropped from present 8 for 24 presents. No light probe loaded at that
  scroll. "vk: scroll watch" now also gives, for each program in its list, what its first draw went into (size, colour
  targets, format, depth, layer; mesh, indirect, count, instances) or its first dispatch's groups.
  Round 11 (2026-12-08, log `triforce-work\logs\triforce_log_round11.txt` from line 29233, no camera try; the user: "still
  seeing loading and enemies disappear"): no file loaded after the scroll. The game camera's eye was at the old place
  in the first update, then 21, 21, 11, 4 m off. The programs that drew nothing: draws `46c14f8ee79c5349` and
  `2cf34ce7fd88b7d8` (into the 2560 x 1440 colour target of format 122, `B10G11R11_UFLOAT`, with depth; 1317 and 2994
  indices) for 15 presents; draw `400655db8f12d0bc` (into a 1280 x 720 target of format 97, `R16G16B16A16_SFLOAT`, 12
  indices x 8 instances) 0 for 4 presents, then back by 1 at a time over 45; dispatches `6aa82471d089176d`,
  `011c42ce93f8ec7f`, `7de16ed13c97bf37`, `470641f737217061`, `01e5510a952e5a9e` for 13 to 15. All the enemies within
  70 m moved and held their places; the 3 `Obj_BrokenBox_A_01` props did not (moved "by position only", 0.2 s later back
  at the old place). The chase's "was N m away (limit 60): put N m from Link" comes every few seconds all through the
  run, not at the scroll only. `Bubble_Green_Bullet_Aura` (45 in all, 8 `Enemy_Bubble_Green` alive; the count only rises, by 5 at a time) is not a kind the scroll moves. What the dropped programs draw (which objects) is not known.
  Round 12 (2026-12-08, log `triforce-work\logs\triforce_log_round12.txt` from line 30011, with `scroll_camera_shift`:
  the game camera's eye and look-at moved by the scroll at the scroll, `+0xe8`, `+0x110` and the one-update overrides;
  the user: "flash still happend"). The override moved the view's eye for the first update (-59.0, the new place); the
  write to `+0xe8` did not hold (191.1, the old place, in the same update); then 82, 44, 15, 5, 1 m off. Link's feet
  read his old place for one update again (`survivors_link_pos` 187.6 at update 1.01). Of 68 actors within 70 m of Link
  before the scroll, 9 were left behind: `Animal_Kokiri_Insect_A` x4, `Animal_Kokiri_Insect_D` x1 (no `Animal_` kind
  was in the scroll's list), `Obj_BrokenBox_A_01` x2, `Item_Token_Gold` x1 (both "by position only", back at the old
  place 0.2 s later), `Enemy_Dekubaba_DekuStickDrop` x1 (moved "by controller", back at the old place 0.2 s later).
  The same group as round 11 drew less for 11 presents: draw `46c14f8ee79c5349` 5 to 1 (4 fewer), draw
  `2cf34ce7fd88b7d8` 1 to 0 (1 fewer), dispatch `011c42ce93f8ec7f` 3 to 0, `6b15293474d5a3f0` 1 to 0 for 12,
  `6aa82471d089176d` and `7de16ed13c97bf37` 2 to 0 for 15; draws `2617da75ccd7f311` and `400655db8f12d0bc` (the
  1280 x 720 target, 12 indices, instanced) 8 to 0, back by 1 at a time. 4 fewer and 1 fewer match the 4 `Insect_A` and
  1 `Insect_D` left behind; that these programs draw the insects is not verified. Draw `5fbaa372e5b10593` (128 x 128,
  108 a present) and dispatches `6f010f268399d2f3`, `372ac1b4e29f8483` drew nothing 2 presents in every 8 for all 45
  presents after the scroll: seen in both runs that moved the game camera at the scroll (1048, round 12), not listed in
  round 11, which did not.
  Changed 2026-12-08, not yet played: `scroll_camera_shift` taken out (it did not stop the flash, and the 128 x 128
  pattern came with it); the scroll moves `Animal_` actors too. The first 3 scrolls still log what was left behind.
  The user, after round 12: the flash is the rocks and the foliage drawn again at the scroll, not the items. Read in
  `gpu/vk/vk_temporal.cpp` `chain()`: the camera motion is corrected for the scroll, but the object motion
  (`capture_motion`, or `actor_motion`) redraws the stored draws at the frame before's stored positions, which are 1
  tile away; a still rock or bush gets a motion of 1 tile, and DLSS throws away its history. Changed 2026-12-08, not
  yet played: on a frame where `framegen_rows::scroll_jump` finds a jump of a whole tile, `chain()` passes `redraws = false` (the camera motion alone
  for every pixel), and `gpu/vk/vk_fsr3_inputs.cpp` sets `o.history = false` the same way. That the rocks and foliage
  are these stored draws is not verified.
  Round 13 (2026-12-08, stage gen_v24, log `triforce-work\logs\triforce_log_round13.txt` from line 24439, with the change
  above; the user: "still seeing problems at the edge - worse now it looked like the whole level changed a bit"). One
  scroll, Link -187.6 to 62.4; DLSS "the history kept". Insects now move with the scroll; left behind: 2
  `Obj_BrokenBox_A_01` (no controller, no body found by `survivors_body_shift`: back at the old place 0.2 s later). The
  probe blocks `X3_Y0_Z3`, `X3_Y1_Z3` loaded right after the scroll (first visit). Draw `5fbaa372e5b10593` drew nothing
  2 presents in 8 again, with no game camera move: so that pattern does not come from the camera tries.
  Found (read): the light probes light the volume fog (wiki `env-fog.md`, `baked-light.md`), and the probe grid in the
  mod was x -116..140, z -110..146 (its meta). Link stands at x or z +-187.5 before every scroll and +-62.5 after it, so
  the view goes from outside the grid to inside it at every scroll. Made 2026-12-08, **not loaded, not played**: an
  8 x 2 x 8 grid, x and z -256..256 (`make_probes.py`, now with `PROBE_OUT`), in `triforce-work\probes_8x2x8`; its light
  at Link's place before the scroll (-188, 102, 28) is the same as 250 m on (64, 102, 28). Load with game closed:
  `triforce-work\probes_8x2x8\load_probes.ps1` (`-Restore` puts the 4 x 2 x 4 back). 128 blocks were never loaded
  before: a crash in thread BakeProbe is possible (wiki `baked-light.md`). Remade the same day from gen_v25's ground
  table (it differs from gen_v24's); the gen_v24 set is in `triforce-work\probes_8x2x8\romfs_gen_v24`.
  Round 15 (log `triforce-work\logs\triforce_log_round15.txt`, scroll at line 83343, 8 x 2 x 8 probes on gen_v24; the user:
  "still seeing texture reloading - rocks go black then reload"). Scroll watch: draw `1630acc6e92f2d0f` (into the
  2560 x 1440 colour target, format 122, depth; 54 indices, 1 instance) 55 a present, then 0 for 27 presents, then back
  1 to 4 a present (44 at present 45); the 1048 run shows the same draw 0 for 16 presents, then back 2 a present. Dispatch
  `02ac96678a4d1fdf` 12, then 0 for 26, then 6. No present hold, no "sampled as the dummy", no file loaded at the scroll.
  What `1630acc6e92f2d0f` draws: not known. The game draws a stand-in for an object its occlusion count hid
  (`gpu/vk/vk_replay.cpp` "occlusion queries" notes). Test asked for (no build): `RX_VK_OCC_QUERY=0` (counts off: every
  object visible to the game) and `RX_VK_LOG_REMADE=1` (each texture made again after its eviction logged).
  Probes remade from gen_v26's ground table (2026-12-08); the gen_v25 set is in `triforce-work\probes_8x2x8\romfs_gen_v25`.
  Round 16 test (log `triforce-work\logs\triforce_log_round16_scrolltest.txt`, `RX_VK_OCC_QUERY=0`, `RX_VK_LOG_REMADE=1`,
  scroll at line 15464): draw `1630acc6e92f2d0f` 167 a present, 0 at the scroll's present only (all draws fall there:
  885 against 1250), then 194 at once. Dispatch `02ac96678a4d1fdf` does not drop. No texture made again near the scroll
  (the last at line 4965). With the counts off the 27-present drop is gone: it comes from the occlusion counts, not the
  texture cache. The user's words on black rocks at this scroll: not yet in. Fix planned, not made: no counts written
  for a short time after a Survivors scroll (the records keep 4096, visible).
  Dark floor patches (round 16): walkable ground just over 101 m took the cliff-top floor light (wiki `baked-light.md`,
  `bake_gi` decoded); the layout session's gen_v28 keeps the open floor at or under 100.8 m. Probes remade from gen_v28's
  ground table (2026-12-08); the gen_v26 set is in `triforce-work\probes_8x2x8\romfs_gen_v26`.
  Collision gaps in gen_v31_hand2 (2026-12-10, the user's play test: ruin slabs, wall block, cube pillars, small cubes and
  the slopes at the bottom of the cliffs had no collision):
  - **verified** (read-back of the mesh height, scratchpad `readback.py`): `make_gen_collision.py` has a vertex every
    0.98 m and read the raised map (`rocks.bin`) only at the vertices. Props under about 1-2 m wide, and the 0.5 m band
    the rock pass cuts at the bottom of tall rocks (`ROCK_EDGE`), fell between vertices: 47% of the drawn prop area stood
    over 0.3 m above the collision.
  - fix, stage `gen_v31_hand3`: `add_thin_collision.py` with 61 kinds (`gen_v31_hand3\thin_kinds.txt`), then
    `GC_ROCK_MAX=1 make_gen_collision.py`: each vertex takes the highest raised texel within 0.49 m (raised texels only).
    Read-back: 1% open. Collision may stand 0.5 m past a prop's edge. Blocked floor 3.2% -> 7.1%, open floor still one
    area. Without the option the script makes hand2's file byte for byte. Not tested in the game.
  Scroll edge test (2026-12-10, stage gen_v31_hand2, no enemies): `triforce-tools\scroll_edge_run.ps1 [-Hold] [-Runs n]
  [-Start x,z] [-Edge x]` puts Link at `TRIFORCE_SURVIVORS_TEST_START` (172,65.5: the one open straight line across x 187.5),
  measures the stick, walks him +x, takes about 75 shots round the crossing and keeps the scroll log lines
  (`survivors_tiles\scroll_edge_test.py`; out: `triforce-work\scroll_test\<run>\`). 3 crossings (plain_2, hold_1, hold_2):
  - **verified**: the top-down view drew one frame 250 m back: `survivors: scroll view 1.00` Link's actor 187.6 while the
    follow point was -63.0 (gap over 10 m: snapped), then -62.4 the next frame. `TRIFORCE_SURVIVORS_SCROLL_HOLD=1`
    (`survivors_camera.c`) removes it (follow -62.8 in both hold runs).
  - **verified**: rocks go pure black for about 20 shots after the crossing, with or without the hold (shot +5 pictures;
    dark share 0.03 before, 0.054 after). No file loads at the scroll. The draw watch, all 3 runs: dispatches
    `7fb53ed102dd9908`, `1edcebcbdef49f2d`, `5dfe4c526b9124e9` and draw `507e946d64f2d55e` (all on 3072 x 3072; the draw
    depth only, layer 1) drop to near 0 and build back over about 45 presents. That these are the shadow cascades
    (wiki `camera-view-render.md`, views 5+) is a guess from the depth-only layered target. Not known yet: whether the
    black comes from them or from the light files' split at x 0 (Link goes from file X1 to X0).
  - **verified** (run `plain_x0_1`, `-Start -18,-63 -Edge 0`): a walk across x 0 with no scroll keeps the rocks lit in
    every shot. So the black rocks come from the 250 m jump, not from the light files' split.
  - **verified** (runs `hold_1`, `hold_nocut_1`, 2026-12-10 build with `scroll_scene_record` in `survivors_scroll.c`): the
    game's scene cut test returns 2 (eye moved past its limit) on the scroll's frame. `TRIFORCE_SURVIVORS_SCROLL_NOCUT=1`
    sets scene record `+0xc` bit 3 for 1 s: the result is 0, but the 3072 x 3072 programs drop and refill the same and the
    rocks still go black (`hold_nocut_1\pair.png`). So the cut is not the cause.
  - **seen** in the shots: the two sides do not match. At x 187.6 a tall fir stands over the rock; at x -62.4 (the same
    place 250 m on) there is no fir and a large bush is in front.
  - **verified** cause of that mismatch: the stage file's actors match on both sides (2 extra small props at x -62.4
    only). The scattered props do not: the log shows `props: scrolled -250.0 0.0, 28 moved`, then `removed 20`, `made 61`
    (31 before). One frame after the scroll `oot_topdown_note` copies `survivors_link_pos` from Link's actor, which still
    holds the old place, so `survivors_props_tick` sees Link 250 m from his props, removes them and makes them again, never
    within 4 m of Link. Broken boxes also go back 250 m at a scroll (`by position only` in the scroll report).
  - fix 1 (2026-12-10, `survivors_props.c`): the props tick waits 0.3 s after a scroll before it removes or makes props.
    **verified** (run `hold_1` after it): `26 moved`, `removed 5` in all; every prop's `+0x31c` is at its new place 0.2 s on.
  - **seen** in the same run's shots: no tree is drawn after the scroll, though the log puts `Obj_Tree_A_01` 10 m from
    Link. Trees move `by position only` (no controller, no body): `+0x31c` changes, the drawn model does not. Where the
    game keeps a tree's drawn place: not found.
  - fix 2 (not yet tested in the game): at a scroll, props moved by position only (trees, boxes) are removed and made
    again at the new place; the first make after a scroll may make 16 props, as near as 1.5 m to Link
    (`survivors_actor_shift` returns how it moved the actor).
  - fix 3 (2026-12-10, on by default): the top-down view holds its follow point at a scroll (`survivors_camera.c`;
    `TRIFORCE_SURVIVORS_SCROLL_NO_HOLD=1` turns it off), and `survivors_scroll_camera` writes the game camera's
    one-update overrides (`+0x180` eye, `+0x198` look-at) at Link plus the offsets from before the scroll, for up to 30
    updates while the eye is over 1 m off (`TRIFORCE_SURVIVORS_SCROLL_NO_CAMHOLD=1` turns it off). **verified** (runs
    `plain_camhold_1`, `plain_occoff_1`): "scroll view 1.00 ... (held)", no frame drawn 250 m back; the game camera's
    view is at the new place from update 1.01.
  - **verified** (run `plain_occoff_1`, `RX_VK_OCC_QUERY=0`, 0 draws left out by an occlusion count): the rocks still go
    pure black for shots +2 to +14 (dark share 0.015 before, 0.05 after). So our occlusion counts are not the cause.
  - **seen** (`plain_camhold_1\f_030.png`, shot +6): 3 rocks pure black; `same_pair.png` (still, 250 m apart): all lit.
  - Draw watch in these runs: dispatch `011c42ce93f8ec7f` (2560 x 1440) 0 for 12 presents; `1edcebcbdef49f2d` and
    `5dfe4c526b9124e9` (3072 x 3072) 1 for 18; `7fb53ed102dd9908` back after 3. Which of them lights the rocks: not known.
  - **read** (user's log `logs\triforce_log_round5_user.txt` line 187613): at every scroll the props code deleted the
    scattered props near Link that move "by position only" (trees, grass, boxes: their drawn model does not follow
    `+0x31c`) and made them again at the new place (`props: scrolled 0.0 250.0, 7 moved, 11 to make again`). The user:
    this is the level being rewritten at the edge.
  - fix 4 (2026-12-10, built, **not played**; `survivors_props.c`): twins. When Link is within `TWIN_LEAD` (30 m) of a
    scroll line, `place_all` also makes every scattered prop and seam blocker round him at its place moved by the coming
    scroll (`twin_offsets`: x, z or both), 250 m away. At the scroll the twins become the props, and the ones left
    250 m behind are removed; nothing near Link is removed or made. A prop with no twin yet keeps the old way.
    Dekubaba (enemies) get no twin: the scroll moves them. Log: `props: scrolled ...: N twins took over, N left behind
    removed`. Twins of a line Link walked away from go 12 m past `TWIN_LEAD`.
  - User, 2026-12-10: "the fog also reload on the boarder". The full-screen compute pass `011c42ce93f8ec7f`
    (2560 x 1440) stops for the same 12 presents as the rock draws (run `plain_tex_1`). That it is the fog: not verified.
  - Run `plain_bake_1` (hook `hos_sv_bake_stream`, main+0x81fba0): one block change at the scroll, x block 1 -> 0,
    64 ms after it (call 2); z block 0 stays; the far block stays -1 -1; `+0x2b6` is 1 on all 40 calls. The same run's
    camera log has Link at 187.7 (his old place) on scroll frame 1.01, then -62.3.
  - User, 2026-12-10: light maps are done ("we dont need to worry about light maps anymore since we fixed the black
    rock issue"). Light-map work stopped here; the bake stream hook stays in for now.
  - User, 2026-12-10: the rocks are not on screen at all for those frames ("they ARE NOT ON SCREEN AT ALL"), and the fog
    reloads too: something reloads the assets and the fog at the scroll. Not a draw problem.
  - Read (2026-12-15, `build\ghidra\bakescene_fn_2026-12-10.txt`): the bake stream calls the bake setup
    `0x7000825540` (at `0x7000820970`) only when the scene settings object it reads (a global's `+0x38`, its `+0x150`)
    is not the one it holds at `+0x130` -> `+0x150`: a new GameBancParam. That a new one comes at the scroll: not
    verified; hook `hos_sv_bake_setup` and the file log window (`host/nn_fs.c` `hos_fs_window_*`, 3 s from each
    scroll, `fs window +<ms>:` lines) are in for run `plain_reload1_1`.
  - Run `plain_reload1_1` (2026-12-15): the bake setup is **not** called at the scroll (once only, at the stage load).
    What loads at the scroll: 12 probe files `Bake/Probe/Scene/LostWood_Child/X{1..4}_Y{0,1}_Z{6,7}_{0,1}.bkprb.zs`,
    opened from +52 to +178 ms (ARes Loading threads). Then nothing for the scene until +1220 ms (insect textures) and
    +2000 ms (a pot). The rock draws and dispatch `011c42ce93f8ec7f` stop from present 0 to 11, as before. That the probe
    load is what holds them back: not verified.
  - Run `plain_probedelay_1` (`HOS_FS_WINDOW_DELAY_MS=300`: each probe read after the scroll waits 300 ms): the probe
    files open from +35 to +2776 ms, but the rock draws and dispatch `011c42ce93f8ec7f` are back at present 12, as
    without the delay. **The probe load does not hold the rocks back**: the 12 presents are a fixed count.
  - Read (2026-12-15): probe blocks are asked for each frame by `0x7000821840` (from the bake stream at `0x70008206b4`):
    per block, its level from the probe map (`bake +0x3f0`, `+0x18` int per block; the camera position written at
    `+0x20`/`+0x28` at `0x7000820654`, then the map's vtable `+0x10`) against each level's limit: a load (type 0) or
    unload (type 1) request to `0x7000822310`; `0x70006f0d90` runs the queue and opens `%s/X%u_Y%u_Z%u_%u.bkprb`.
  - Tried (2026-12-15, run `plain_worldbox_1`): `WorldAabbMin/Max` +-500 in the GameBancParam
    (`survivors_tiles\set_world_box.py`): Link falls through the floor at once, again and again (`survivors: pit`).
    Put back (+-125). The game's box is x, z -125..125: before a scroll Link (x 187.5) is outside it, after it inside.
  - `StaticCompoundMode`/`StaticCompoundUnitSize` are read with `Phive/StaticCompoundBody` (physics), not the drawing.
  - Run `plain_x0_walkx0_1` (2026-12-15, `-Start -18,-63 -Edge 0`, `RX_VK_SCROLL_WATCH_X=0`: the draw watch from where the
    camera walks across x 0): the rock draw `46c14f8ee79c5349` stays on every present (6, then 5 as one leaves the view)
    and dispatch `011c42ce93f8ec7f` never stops. User: no flashing. **The light-map cell change does not cause the
    gap; the scroll does.** (A try from x 115 put Link against a wall: he did not move. Use the test's own places.)
  - Run `plain_bakediff_1` (2026-12-15): the bake scene's first 0x480 bytes, 4 frames before the scroll and 20 after: only
    `+0x2a4` (the x block) changes. No counter there: the 12-present hold is not in the bake scene object.
  - Run `plain_rocknoskip_1` (2026-12-15): the 17 Lost Woods rock kinds (470 actors) got their own LOD file with
    `EnableDrawSkip` and `EnableCalcSkip` = 1116623846 (Player's value; the default is 3872336394; enum names are murmur3
    hashes, 4283817802 = `Ignore`), by `survivors_tiles\set_rock_lod.py on` (`off` removes them; removed after the run).
    Same gap: `46c1`, `310e` and `011c` 0 for 12 presents. So the game's draw and calc skip of far actors is not the
    cause. (Actor packs open by path, `content:/Pack/Actor/<name>.pack.zs`, so the mod's packs were the ones used; the
    rock packs' own open was not logged.) `UseOcclusionQuery` not tried: the occlusion counts were ruled out before.
  - Run `plain_nocut_nocutgap2_1` (2026-12-15, `build_scroll_test.ps1 -NoCut`; `scroll_edge_run.ps1` removes
    `TRIFORCE_SURVIVORS_SCROLL_NOCUT` unless it gets `-NoCut`): "no cut for 1 s", record `+0x7338` 0, scene `+0xc` 8.
    Same 12-present gap in `46c1`, `310e`, `011c`. So the game's camera cut is not the cause of the vanish either.
  - Run `plain_x125_walk125b_1` (2026-12-15, `-Start 112,14 -Edge 125`, `RX_VK_SCROLL_WATCH_X=125`): Link walked x 112 to
    180 across x 125 (the world box and 250 m unit edge) with no jump: no draw or dispatch dropped. Ruled out. (z 14 is the
    one line from x 105 to 150 clear in the ground, rock and floor tables; (115, 65.5) is open in them but Link did not move.)
  - Also in every scroll watch (seen, not explained): 6 one-a-present dispatches (`3e6fe279463b020e`, `5b9ba94d1c822e80`,
    `78ccf14779ec3efb`, `6e99cf893ff286f1`, `6b176c683d045857` indirect 1 x 1 x 1, `761a4bbf648db6a3` 555 groups) stop at
    present 1 for 34 presents; the 3072 x 3072 dispatch `7fb53ed102dd9908` falls 328 -> 44 for 3 presents; draw
    `400655db8f12d0bc` (1280 x 720, 9 instances) 7 -> 0, then back by one every ~7 presents. All dispatches fall from
    ~747 to ~450 for 3 presents. 10 textures made at present 0, 10 MB uploaded at present 3.
  - Draw `46c14f8ee79c5349` is a shader program; its first draw (810 indices, 1 instance) is `Land_Kokiri_Rock_A_08`
    (`Model/Land_Kokiri_Rock_A.Land_Kokiri_Rock_A_08.bfres.zs`, mesh 0 has 810 indices; 124 in the map, all `Bakeable`).
    The 549-index draw `310e017268637a16` is not matched yet. Other rock models (`Rock_A_10` 756, `Rock_A_07` 861) draw
    with other programs, so the gap belongs to some materials, not to every rock.
  - Read (`build\ghidra\renderinfo_user_2026-12-15.c`, `0x70004f34c0`): shape render info `has_only_cube_map_lod`
    sets flag 0x400000 at `+0x88`, `disable_deviation` sets the LOD mode byte `+0x87` = 3, `lod_max_deviation` copies
    up to 15 floats to `+0x48`. Nearly every Lost Woods model has the two deviation keys, so they do not single out the
    vanishing rocks.
  - Env cube map settings (`gsys/ModelSceneConfigParam/Main`): `CreateEnvCubeMap` true, 128 px, `CubeMapMaxTexNum` 3,
    `CubeMapParallelUpdateNum` 1; the fog has `CubeMapFogDensityScale`. Draws into 128 x 128 (`66810de46bcc7757`,
    `6cdcf3cfd15fe461`, `26399306c91c02e8`) stop for the scroll's present only. Link to the gap: not shown.
  - Camera-only jump (`TRIFORCE_SURVIVORS_CAMJUMP=1`, run `plain_camjump2_1`): the view object's eye moved 250 m
    (`+0x60`), but the renderer logged no jump and no cut, so the drawn camera did not move. Not a valid test.
  - The scroll's actor search finds 0 `Land_` actors near Link: the `Bakeable` map pieces are not actors at run time.
  - Draw path of the vanishing rock (run `plain_drawcalls_1`, `HOS_NVN_WATCH_DRAW=810`): its draws are recorded once,
    at load, on thread `OptimizeChangeBanc` (chain `8029ff80 < 80293ba0 / 802934f0 < ... < 80455a70 < 83bb5a14`), and the
    game calls that recording many times a frame. After the scroll the calls go on with no gap (`watched recording ...
    after the scroll`, every 25 ms bucket from +75 ms to +1475 ms).
  - Render conditions ruled out (run `plain_condalways_1`, `RX_VK_COND_ALWAYS=1`): every condition forced on, same
    12-present gap. The picture turns white with that switch (it also forces the game's gated clears). Occlusion skips
    in the normal run: 0, 0, 4, 0 in presents 0-3.
  - PowerShell 7.6: `$env:NAME = ''` leaves NAME set (empty); a `getenv() != nullptr` switch stays on. Remove it with
    `Remove-Item Env:NAME` (`triforce-tools\scroll_watch_run.ps1` does this).
  - Where the draws go (run `plain_idxstages_1`, `RX_VK_SCROLL_WATCH_IDX=810,549`: draws of that index count in the
    stream / condition on / drawn): 8 of 810 and 4 of 549 a present; all three are 0 in presents 0-2 only, and 8/8/8,
    4/4/4 from present 3. Program `46c1` stays 0 until present 12, so in presents 3-11 the rock is drawn with another
    program.
  - **Cause found (2026-12-15): the game fades the rocks in.** Run `plain_idxkeys_1`: in presents 3-11 the rock is drawn
    with program `d6dcafdb6d3e77e6` (549-index rock: `eb8d3fb125a10534`) instead of `46c1`/`310e`. Run
    `plain_idxdepth_1`: both test depth EQUAL with no depth write (the rock's depth pass, programs `ffb5...`/`f299...`,
    runs on from present 3); the stand-in has **blending on**, the normal one off. Shader text (`RX_VK_IR`, needs
    `RX_VK_NO_PROGRAM_CACHE=1`): the stand-in's alpha is `c4[96] x c5[428]` (fragment cbuf 4 = bound uniform buffer 1,
    cbuf 5 = buffer 2); it also samples the shadow maps itself (10 compare samples). Run `plain_idxalpha_1`: `c5[428]` is
    1.0; `c4[96]` goes 0.1, 0.2 ... 0.9 in presents 3-11, then 1.0 with the solid program at present 12. The same fade
    runs at the stage start. So: presents 0-2 no rock draw at all (depth pass too), then a 10-frame fade-in, 0.1 a
    frame. Rocks that do not vanish were already drawn before the jump (bigger, or seen at 250 m); the vanishing ones
    are copies that were not drawn from the old place. What starts the fade and the 3-frame wait: not found yet.
  - **The fade in the game (2026-12-15).** `HOS_WATCH` on the fade value (run `plain_fadewatch2_1`, the renderer asks
    for the watch itself: `vk_draw.cpp`, `HOS_WATCH_SECS=2`) caught its writer: `main+0x8c330` (x0 the alpha as a float,
    x1 the shape). It writes the alpha into the shape's uniform buffer and sets the see-through flags (`+0x80`,
    `+0x86`) below 1.0, the solid ones at 1.0. Its caller `main+0x8c0c0` (called from the draw step `main+0x7bb80` for
    each shape with `+0x86` bit 2) takes the object `shape+0x18`: if the object's `+0x58` is set and
    `+0x98 & 0x800f83 == 0x800`, alpha = the byte at object `+0x9e` x a constant (0.1 by the log), and the byte goes up
    by 1 each frame until alpha is 1.0; else alpha 1.0 and the byte is set to `0xff`. `main+0x3ae9ff0` is a copy of it.
  - The fade restart: `main+0xafa950` is a traverser job (x2 the command: `init`, `frch`, `trav`, `uprd`). On `uprd` it
    tests each object of its list (`+0x30` count, `+0x38` array; a second list at `+0x50`/`+0x58`, the byte at `+0xb0`
    says which) that has `+0x98` bit `0x2000` with the view object's `+0x48` (the view is `**0x7004c7f3e0`). Not
    visible: it clears bit `0x1000`. Visible while `+0x98 & 0x803681 != 0x3000` (not shown before): it sets `+0x9e` to
    0 (the fade starts), or to `0xff` when a linked "Reference" object is already shown; then it sets `0x1000`.
    `main+0x3ae36a0` builds the list on `PlacementMgr` about once a second (run `plain_travlist_1`: 1500 to 2300
    objects, from cell 10703 or 10706) and has the same restart code. read (Ghidra `fade_writer`, `fade_reset`,
    `fade_list`).
  - **Why presents 0-2 are empty (2026-12-15).** The static objects' draw set changes only when the traverser runs on
    `PlacementMgr`. Its scheduler `main+0x34c5c0` (each frame, x0 the traverser) reads up to 7 view points from the view
    object (`**0x7004c7f3e0`: 7 points x 2 buffers, 12 bytes from `+0x10`, NaN x for none, buffer bits at `+0xb8`), turns
    each into a cell, and sends `trav` when a point changes cell or moves far enough, at most once in 6 frames. `trav`
    (`main+0xafa950`) rebuilds the list from the cells (`main+0x3ae36a0`, `main+0x34cb20`) and keeps an object when
    the view's test `main+0x2c2e4b0` finds it within its draw distance of view point 0, 2, 3, 4, 5 or 6 (point 1 is
    not tested). After the jump the new copies were 250 m from point 0, so they joined only at the next `trav`
    (+66 ms, run `plain_fadestep_1`), drawn from present 3, and started their fade (`main+0x3ae9ff0`, counter 0).
  - **Fix (2026-12-15), `host/survivors_scroll.c` `view_preload`, on by default:** while Link is past 120 m on x, z or
    both, view point 2 (x), 3 (z) or 4 (both) is his place one scroll on, so the copies there are listed and their fade
    done before the jump; the old contents go back when he is inside 120 m. View point 1 was tried first: it listed its
    cell, but no object passed (run `plain_preload_1`). Runs `plain_preload2_1`, `plain_preload3_1`, `plain_final_1`
    (x scroll only; z and both **not tested**): point 2 was empty before (x NaN); the rock draws are in every present
    after the jump (`8/8/8 | 8/8/8 ...`, before `|0/0/0 0/0/0 0/0/0 8/8/8`), with the solid program; the passes that
    drew 0 for 3 presents before the fix (draws `46c14f8ee79c5349`, `41ded932b0aba56d`, dispatches `011c42ce93f8ec7f`
    (the fog pass), `72999864d78ae1d3`, `7fb53ed102dd9908` 322 -> 40) do not drop now. Frame time not measured.
    `hos_sv_fade_step` (hooks on `main+0x8c0c0` and `main+0x3ae9ff0`) sets the fade counter of an object still at 0
    in the 1.5 s after a scroll to `0xff`: in `plain_final_1` 4 objects, listed at the first `trav` after the jump.
    `TRIFORCE_SURVIVORS_SCROLL_PRELOAD=0` turns the preload off, `TRIFORCE_SURVIVORS_SCROLL_FADE=1` the hook.
  - Draw `400655db8f12d0bc` (1280 x 720, `R16G16B16A16_SFLOAT`, 12 indices x 8 or 9 instances) is Link's foot dust,
    not the fog: model `Ply_Walk_Smoke_00`, part `FootSmoke_YFade`, 8 models (run `plain_fogowner_1`: draw watch
    `HOS_NVN_WATCH_DRAW=12` with `HOS_NVN_WATCH_DRAW_MIN_INST=2`, owner names from hook `hos_sv_part_draw` on
    `main+0x1241320`). After the jump the puffs stay at the old place, so they draw 0; new ones come one a step. Its
    draw checks (`+0x19`, `+0x1a`, `+0xb5`, `+0x32c` 0.5, `+0x378`) did not change at the jump. The probe files do
    not hold it back (run `plain_probedelay_1`). Draw `5fbaa372e5b10593` and dispatches `6f010f268399d2f3`,
    `372ac1b4e29f8483` (128 x 128) drop 2 presents in 8 before the jump too: not from the scroll.
  - User, 2026-12-15 (after the preload fix): "the fog still disappears for a few frames". Cause not found yet.
    `RX_VK_STATS_SCROLL=1` with `RX_VK_DRAW_STATS=<dir>` (wrapper `scroll_watch_run.ps1 -Stats`) dumps the GPU
    statistics of every program 3, 14 and 42 frames after the first scroll. Run `plain_fogstats_1` (jump at frame
    3058; dumps 3061, 3072, 3100): no program with more than 1000 pixels or threads at +14 or +42 had under 60 % of
    that at +3, except the foot dust (`400655db8f12d0bc`) and five small draws (under 6000 pixels). So the fog's
    passes run over the same pixels just after the jump; what changes is their input. Lead (**not verified**): the
    seen fog is the volume fog (it follows the height map, played 2026-12-08), the game has `VolumeFogProbeBakeLightScale`
    (volume fog lit by the baked probes, wiki `baked-light.md`), and the 12 probe files load 36 to 178 ms after the
    jump (2 to 10 frames). Next: the code that picks the probe blocks to load, to load the far side's blocks before
    the jump (wiki `probe-streaming.md`).
  - Probe fix (2026-12-15, built; logs only, not seen by me). The loader has 100 file slots for all levels; the 8 x 2 x 8
    set (64 m blocks) wants about 118 near the camera, so requests wait and the far side's files load after the jump
    (runs `plain_probefix_1`: 6 opens after the jump with a far-side preload; `plain_probefix2_1`: "100 slots, 9 waiting",
    18 opens). Now: a 4 x 1 x 4 set of 125 m blocks from x, z -250 (`survivors_tiles\make_probes_big.py`, 48 block files)
    and `hos_sv_probe_want` (`host/survivors_scroll.c`, hook on `main+0x821840`) sets every block to the finest level when
    all fit the slots (`TRIFORCE_SURVIVORS_SCROLL_PROBES=0`: off). Runs `plain_probeall_1` (128 m set), `plain_probe125b_1`
    and `plain_walknow_1` (125 m set): 0 requests waiting, 0 probe file opens after the jump.
  - Probe light on both sides of the jump (scratchpad `probe_jump.py`: trilinear light over x 147..227, z 39..89, y 100.5
    to 108, against the same points 250 m back): 8 x 2 x 8 set 2.1 % mean change (max 25 %), 128 m set 2.7 % (max 28 %),
    125 m set 0.0 %: its probe step (7.8125 m) goes 32 times into 250 m, so both sides read the same probes.
    Sets kept: 8 x 2 x 8 in `triforce-work\probes_8x2x8_live_2026-12-15` (README there), 128 m in
    `triforce-work\probes_4x1x4`, 125 m (live) in `triforce-work\probes_4x1x4_125`.
  - Rocks after the jump (runs `plain_final_1`, `plain_fogowner_1`, `plain_probeall_1`, `plain_made_1`): the rock draws
    (`46c14f8ee79c5349`, `310e017268637a16`) draw in every present; the other cell's light maps (3056 x 1360 BC5,
    1528 x 680 x 3 BC7) are made and uploaded (10 MB) in present 0, with no stand-in and no upload after. 10 game render
    targets (960 x 540, 1280 x 720, 2560 x 1440) are also first seen at the jump, and again later with no jump
    (`plain_made_1` line 4123, `RX_VK_LOG_MADE=2700`), with or without the game's camera cut.
  - Foliage (parked by the user, 2026-12-15): the Turf file does not repeat every 250 m (1.9 % of its placements in view
    have a twin 250 m on; Moss, Stone, Undergrowth4 100 %), so the grass changes at the jump (scratchpad `fol_jump.py`).
  - Test flow (user, 2026-12-15): `scroll_edge_run.ps1` presses A 4 times about 11 s after the game opens, then
    `scroll_edge_test.py` walks +x from the start place as soon as Link is there, with no stop, for up to 40 s (before:
    a 6 s wait, a stop and still shot at x 180, then 14 s; run `plain_probe125_1` stopped at 186.1 and never crossed).
  - Test flow (user, 2026-12-15, later): `scroll_edge_run.ps1` presses A from the moment the game opens, about twice a
    second, until the control bridge says in play (Continue loads the level); then the walk. Run `plain_nodes4_1` crossed.
  - Ground textures change at the jump (user: "all the terrain textures reload"). Cause (data, runs `plain_walknow_1`,
    `plain_nodes4_1`): the ground tiles 250 m apart are the same bytes at every size, but the game picks the tile size
    and the patch size by the distance from the terrain centre (held at x, z 0). Before the jump (x 187) only 250 m tiles
    are loaded there; after it (x -62) 125 m and 62.5 m tiles. Tried (wiki `terrain-detail.md`): tile distance x 8
    (`TRIFORCE_SURVIVORS_TILE_DIST`, test switch) loads all 125 m tiles but at most 9 of the 64 small ones; patch scale 4
    (`terrain_lod_scale`) needs 1883 pool entries where the game has 1152 (the old crash; `patch_pool_grow` now gives 8192),
    patch scale 8 draws no ground.
  - Tried and undone (2026-12-15, user's pick "same picture at every size"): `triforce-tools\survivors_tiles\same_detail.py
    LostWood_01 250` made every 125 m and 62.5 m tile from its 250 m parent (heights, ground layers, material weights,
    bake_gi; on the parent's points equal by data). The user watched run `plain_watch1_1` with these tiles: "stil flashing".
    So the tile size change is **not** what the user sees. The old tiles are back in the mod (from
    `triforce-work\backup_same_detail_2026-12-15`), the step is out of `make_map_pool.sh`; the tool stays, unused.
  - **What the ground and the fog read at the jump (2026-12-15, logs only).** Tools: `RX_VK_SCROLL_TEX=<program>,...`
    (textures a program binds, once each), `RX_VK_DRAW_STATS=<dir>` + `RX_VK_STATS_SCROLL=1` (pixels a program),
    new `RX_VK_SCROLL_UBO=<program>:<stage>,...` (`gpu/vk/scroll_watch.h`: those stages' uniform buffers every present from 4
    before the jump to 45 after, `vk: scroll ubo` lines; stage 1 fragment, 5 compute), new "not used before" rows in the
    scroll watch; wrapper `triforce-tools\scroll_made_run.ps1 -Tag <t> -Env 'A=1;B=2' [-NoCut] [-Build] [-Watch]`;
    scratchpad readers `ubo_series.py`, `ubo_patterns.py`.
    - Ground programs (run `plain_ground1_1`): `695ed228eb27e703` the main ground draw (108 draws, 1.8 M pixels; binds the
      tile's height, bake_gi, mate, bake_ao, 3 material arrays 1365 x 1365 x 90, the 128 px cube map, one 2560 x 1440
      texture), `58ad8db34a72f9ec` its depth and shadow draw (480 draws). **Neither binds a texture after the jump that it
      did not bind before it**: the ground's textures do not reload.
    - `64b82cf07fe2387e` (reads two tile heights; 0 draws before the jump, 24 a present from present 15) makes 0 to 103
      pixels: not what is seen.
    - Fog: 3D compute passes `27ee9883e2a20323` (16 x 9 x 12 groups), `735456b1f220de07`, `ee7764a6b1ef459c`. (A dispatch
      key in the scroll watch has lost its top bit: `011c42ce93f8ec7f` there is not a real key.)
    - Run `plain_ubo1_1`, the jump's present is 0. The game starts its lighting data again at the jump: scene buffer
      (`695e` s1 u0, 0x3500 bytes) `+0x940..+0x998`, a 32 x 18 x 12 grid, is 1 x 1 x 1 with range 25000 in present 0 and
      32 x 18 x 10 in present 1; `+0xc10..+0xc30` (32 x 18) is off in presents 0 and 1; the 576-value table from `+0xc40`
      keeps the old view's values in presents 0 and 1 and settles over about 20; `+0x15c..+0x1bc`, `+0x20c` are the view
      of the present before (250 m off in present 0). Fog view buffer (`27ee` s5 u2) `+0x1c8` is 1 in every present and
      **0 in present 0**; `+0x10c..` is the view before. Other late values: u3 `+0x230`, `+0x290` jump in present 1,
      `+0x240` in present 2; cube map buffer (u11) `+0x30/+0x70/+0xb0` (x 178.01) and its timer `+0x16c` in present 2.
    - Run `plain_nocut_ubo2_1` (`-NoCut`: scene `+0x12` stays 0): **all of the above still happens**. So the game's cut
      test is not the trigger.
    - **Cause (read in the game code, wiki `render-history.md`):** the renderer keeps the camera of the frame before in
      several places and checks it against the new one itself. The fog's view buffer builder `main+0x471580` sets its
      "history is good" flag to 0 when the camera moved over 5 m in a frame. A scroll is 250 m, so every such check fails
      and every reprojection reads from 250 m away. Found with a data watch on the buffer word (new
      `RX_VK_SCROLL_UBO_WATCH=<want>:<slot>:<hex offset>` + `-Watch`, or `SCROLL_TEST_WATCH=<hex addresses>` in
      `scroll_edge_test.py`, both through `HOS_WATCH`) and Ghidra (`build\ghidra\fogflag_2026-12-15.c`).
    - **Fix 1 (built 2026-12-15, run `plain_hist1_1`, logs only, not seen):** hook `hos_sv_view_history` on
      `main+0x471580` (`host/survivors_scroll.c` `view_follow_scroll`): the view the builder kept (`owner +0x10e8`) moves
      by the scroll when it is whole tiles from the new view. Log: "the view buffer's last view ... moved -250 0 m with the
      map"; the fog's last view in the scroll's present is 61.47 (before -188.48) and its flag `+0x1c8` stays 1.
      `TRIFORCE_SURVIVORS_SCROLL_HISTORY=0` turns it off.
    - Hook `hos_sv_scene_history` on `main+0x6bc520` (each pass entry's `+0x80` against `+0x40`): **did nothing** in
      `plain_hist1_1` (no log line; scene buffer `+0x15c` still the old view in the scroll's present). Not understood yet.
    - Still open after fix 1 (run `plain_hist1_1`): fog settings buffer u4 `+0x104` is 0 in the scroll's present and
      `+0x1a8`, `+0x1ac` are odd for 2; Link's place in the environment buffer (`+0x230`, also u4 and u5 `+0x10`) is one
      frame late (a system reads it before the scroll in that frame); the cube map buffer's blend `+0x1a4` dips in present 1
      and runs 0.73 to 0.54 over presents 8 to 14 (a new capture is blended in); the light grids `+0x940` and `+0xc10` are
      the default in the scroll's present (before fix 1 `+0xc10` for 2 presents); the shadow values follow 1 to 2 late.
    - User after fix 1 (2026-12-15, own run): "still flashing".
    - **Cause 2: Link was not in the scroll's frame.** `oot_build_topdown_view`'s hold put the view at the new place in
      the scroll's frame, but Link's actor takes the controller's move one update late (log `Link's actor 187.7 ...
      BEHIND by one scroll (held)`; the environment buffer's player place `+0x230` one present after the camera's
      `+0x210`). So that frame showed the new place with Link 250 m away, and the game's own data for it was mixed.
    - **Fix 2, the two-step scroll (built 2026-12-15, run `plain_twostep1_1`, logs only, not seen):**
      `survivors_scroll_tick` now only asks Link's controller to move; `survivors_scroll_finish` (called from
      `host/hos_main.c` after the frame's top-down view and HUD) moves the other actors, the foes and drops and the
      scroll's count. The next frame has Link, the others and the camera at the new place together.
      `TRIFORCE_SURVIVORS_SCROLL_TWO_STEP=0`: the old one-step way. Log, against the runs before: no `BEHIND` line;
      player place and camera step in the same present; draws in the scroll's present 873 (before 678) and the next 884
      (before 762); textures made in it 3 (before 13 to 15: the 10 render targets no longer come); the cube map passes
      keep their 6-on 2-off cycle (before they started again); the 3D light grid `+0x940` no longer goes to the default;
      fog u4 `+0x1a8` odd for 1 present (before 2).
    - Still open after fix 2 (run `plain_twostep1_1`): the scene buffer's view of the frame before (`+0x15c`) is the
      old place in the scroll's present (`hos_sv_scene_history` does nothing yet); the 2D grid `+0xc10` is the default
      for 2 presents; Link's foot dust (`400655db8f12d0bc`) stays at the old place and comes back one puff at a time.
    - User after fix 2: "still flashing", then two frames of their own: "THE WHOLE MAP CHANGES. the floor layout and
      textures, the grass, the trees. only the rocks and props stay the same".
    - **Every frame at the jump (2026-12-15).** `RX_VK_SHOTS=<dir>` + `RX_VK_SHOT_GO=<file>` saves every present while
      the file is there; `scroll_edge_test.py` makes it 3 m before the edge and removes it 1 s after the crossing;
      scratchpad `frame_diff.py <dir> <jump present>` gives each frame's change against the one before (3 x 4 areas) and its
      mean red, green, blue. Run `plain_every1_1` (fixes 1 and 2 in): change in the jump's frame 19.4 against 10.7 normal;
      blue 27.4 -> 17.3, back to 23 in the next frame and to 27 over 25. The two frames (`shots_every1\vk_000832.png`,
      `833`): other grass, other small trees, the blue fog gone, the floor's edges softer before; rocks the same.
    - **Cause 3: the plant files did not repeat every 250 m.** `survivors_tiles\periodic_plants.py --check`: Turf 1.5 % of
      placements have the same one 250 m back (`turf_carpet.py` scatters over the whole map with one random stream);
      LowTree 0.0 % and Ornament 0.0 % (`make_lowtree.py` `to_copy` puts each plant into one copy picked at random); Moss,
      Stone, Undergrowth4 repeat where they reach (Moss stops at 212 m: the 16384-cell list).
      **Fix 3:** `periodic_plants.py FILE...` (no `--check`): a cell file keeps the placements within 125 m of the middle
      and puts them at every copy inside the file's reach; a record file (fixed count) keeps a random share of the plants
      and puts each at every copy. Lost Woods Turf (full, med, low), LowTree and Ornament (Child and Adult) are in the
      mod since 2026-12-15 (old files: `triforce-work\backup_foliage_2026-12-15`); check after: Turf 100 %.
      `make_map_pool.sh` runs it after `make_foliage_levels.py`.
    - **Cause 4: the floor's detail depends on the place** (the centre is fixed, see 2026-12-03). **Fix 4:** the
      same-detail tiles again (`same_detail.py LostWood_01 250`, in the mod and in `make_map_pool.sh`; old tiles
      `triforce-work\backup_same_detail_2026-12-15`). Cost: the floor is 0.98 m a texel everywhere.
    - Run `plain_every2_1` (fixes 1 to 4): the jump frame's change is 12.6 against 11.4 to 13.0 beside it; the two
      frames (`shots_every2\vk_000875.png`, `876`) show the same trees, grass, rocks and floor; **the fog is still gone**
      in the jump's frame (blue 26.5 -> 18.3, the picture 5 % darker).
    - **Cause 5 (read, `build\ghidra\fogparam_2026-12-15.c`):** the fog settings buffer builder `main+0x46fee0` keeps the
      camera's place (`owner +0x310`) and two world-to-clip matrices (`+0x31c`, `+0x35c`) of the frame before, and starts
      them again when the camera moved far in one frame. Hook `hos_sv_fog_history` moves them with the scroll (run
      `plain_every3_1`).
    - Run `plain_every3_1` (fixes 1 to 4 and `hos_sv_fog_history`, built 2026-12-15): log "the fog settings' last camera
      ... moved -250 0 m with the map (2 of 2 matrices)", the matrix `u4 +0xcc` goes on without a repeat. **The fog is
      still gone in the jump's frame** (blue 26.4 -> 17.8, then 23.6, then slowly back; `shots_every3`). The fog pass's
      buffers still differ in that one present in: scene buffer `+0x950`, `+0x958` (12 -> 10 depth slices), `+0x968`,
      `+0x970`, `+0x988`, `+0x994` (16.7 -> 18.3), and u4 `+0x24` (0 for one present). u4 `+0x1a8`, `+0x1ac` are not
      written by the builder (stack left-overs): not a lead. Next: what gives the depth grid 10 slices in that frame
      (the 0x90-byte block from the pass entry's `+0x2d8` object, wiki `render-history.md`); the object at 0x1099c11710
      is not the pass entry (run `entryw1`: its `+0x2d0..` hold 1.0).
    - State of the mod and build after this round: same-detail tiles, repeating Turf / LowTree / Ornament, two-step
      scroll, the two history hooks. Known left: the fog's one-frame loss; Moss ends at 212 m (the view reaches 227 m
      before a jump); Link's foot dust stays behind; the floor is 0.98 m a texel everywhere.
    - **The fog at the jump (2026-12-15, user: "fix the fog").** The blue film is the camera's 2D-volume effect
      (wiki `floor-fog-2dvolume.md`): a simulation in a 512 x 512 texture (format `R16G16B16A16_SFLOAT`), written by three
      4-vertex draws (`225f03807cca68ed`, `63e9b251c216dae3` one a present, `39c52eabeadaf650` two; new
      `RX_VK_SCROLL_TARGET=<w>x<h>,...` lists the programs that draw into a target of that size) and read by the ground
      program (binding 29). Its centre is whole metres (the draws' u10 `+0x00`); the ground reads it through two windows
      in the environment buffer: `+0x240` (corner / 32, a 32 m window) and `+0x290` (corner / 16, a 16 m window).
      Measured (new `TRIFORCE_SURVIVORS_SCROLL_FOG=1`: the effect control's place per update, `hos_sv_volume_kind`):
      the control takes the camera actor's place of the frame before (it runs before the camera), so the 32 m window and
      the simulation's centre are one frame late: in the jump's frame they are at the old place, and after it the passes
      run double for 31 presents (`39c5` four times for 9). The 16 m window follows the game camera in the same frame.
    - Tried: the game camera one update ahead of Link (override in `survivors_scroll_tick`): the 32 m window is right in
      the jump's frame (blue there 24.6 of 26.4, before 17.5), but the 16 m window goes one frame early (blue 21.1 in the
      frame before). Taken out. Holding the control's own place for that update: no use (it is read before the hook).
    - Fix in test (run `plain_every8_1`): hook `hos_sv_fog_control` on the control's update `main+0x2658f80`: once after
      a scroll it moves the camera actor's place (`controller +0x10` object `+0x31c`) by the scroll before the control
      reads it.
    - Runs `plain_every8_1` to `plain_every13_1` (2026-12-15): **the fog is not fixed.** Facts:
      - The control's place (`control +0x48..+0x50`) is written in its own update `main+0x2658f80` from the gameplay
        view's float eye (`view +0x38`). verified (watch `ctrlw2`; run `every10`: the hook moved the eye, the place followed).
      - The control's place does not set the simulation's centre: with the place 1, 2 and 3 updates ahead of Link (runs
        `every10`, `every11`, `every12`) the centre (`u10 +0x00`) and the 32 m window (`u12 +0x240`) still change one
        present after the jump. verified.
      - Run `every13` (game camera one update ahead, the view's float eye put back in the same update): no change.
      - Frames `shots_every13` 940, 941, 942: the fog's light wisps are missing in the jump's frame only (blue 26.7 ->
        18.2 -> 24.0); the next frame has them again, in another pattern.
      - The sim draws' u10 is a 0x210-byte camera block (place x in whole metres at `+0x00`, `+0x130`, `+0x1b0`, minus it
        at `+0x70`, a serial at `+0x200`), copied by `main+0x1236a40` from `*(draw state +0x30)` (watch `simw1`,
        `build\ghidra\fogsim_2026-12-15.c`). What sets that block's place: not known.
      - Next: `TRIFORCE_SURVIVORS_SCROLL_FINDSIM=<skip>` (memory search for that block at the control's 150th update, then
        a data watch on 4 of them, `scroll_find_sim`). Run `simf1` found 0 blocks: not explained. Counters were added;
        that version is built (2026-12-15, the `center1` build) and not run with `FINDSIM` since.
      - Taken out: the control hook's eye move and the camera-ahead test. `hos_sv_fog_control` now only asks watches.
    - **The floor fog keeps its window and its content at the jump** (2026-12-15, run `plain_fluid2_1`; the user, after
      that run: "looks like it worked"). Cause and change:
      - The producer is the fluid step `main+0x46b8a0` (wiki `notes\ghidra\floor-fog-fluid.md`). Each step it takes the
        `Main` view's eye, keeps the centre and the window's corner in the view's record, shifts the simulation by the
        corner's change, and gives the ground the corner of the step before. A 250 m move is a shift of 4000 texels of
        512 (the content is gone), and the ground reads the old window for one frame. read; a data watch named the step
        as the window's writer (run `plain_fluid1_1`, `TRIFORCE_SURVIVORS_SCROLL_FLUID=1` with `-Watch`).
      - `hos_sv_fluid_history` (`host/survivors_scroll.c`; hook at the step's entry, `nx2/oot_patches.py`): when the new
        centre is whole scroll tiles (within 20 m) from the kept one, it moves the kept centre, the whole-metre centres
        and the window's corner by those tiles before the step runs. Off for one run:
        `TRIFORCE_SURVIVORS_SCROLL_FLUID_KEEP=0` (or `TRIFORCE_SURVIVORS_SCROLL_HISTORY=0`, with the other history hooks).
      - Run `plain_fluid2_1`, uniform log of program `225f03807cca68ed`, 4 presents before | from the jump's present:
        sim centre x 187 188 188 188 | -62 -62 (before the change: | 188 -62); 32 m window 5.375 | -2.4375 (before the
        change: | 5.375 -2.4375); the 16 m window, Link and the camera change in the jump's present, as before. Log:
        "the floor fog's centre in record ... moved -250 -0 m with the map". verified (values).
      - Not measured: the picture of the jump's present. The test's own frames skipped that present, and the
        per-present folder `shots_fluid2` was not written (I removed the folder before the run; that this is the cause
        is not verified).
      - Still as before: the fog's emitter block (`u11`, place x 178.013 in runs `simf3` and `fluid2`) fades out after
        the jump and one at that place - 250 m takes over. The cause is not known.
      - Diagnostics left in, off by default: `TRIFORCE_SURVIVORS_SCROLL_FLUID=1` (the fluid object's words near the eye
        at the control's 150th update, the words that change in the 4 updates from a scroll, the centre every 400
        steps), `TRIFORCE_SURVIVORS_SCROLL_FINDSIM=<skip>` (the memory search, now with a 0.01 tolerance and a pass for
        pointers to the blocks; not run in this form).
    - **A bigger floor fog: tried, the user said no** (2026-12-15, the user asked: "can we increase the size of the
      fog?"; after a look in the game: "looks bad - revert"). A test build's switch `TRIFORCE_SURVIVORS_FOG_BIG=1` made
      `hos_sv_fluid_history` set the fluid object's flag 0x800000 (the game's own 64 m window; wiki
      `floor-fog-fluid.md`, "Big mode"). The switch is taken out of the code; the fog stays at 32 m. Do not try this
      form again.
      - Run `plain_big1_1`: no crash, crossed the edge. The step used a 64 m window (log: size 1024, window -83 / 64).
        The simulation's draws still went into 512 x 512 targets, so the same 512 texels cover 64 m.
      - Frames `shots_big1` against `shots_uni1` at the same place: fog on the same low ground, smoother and lighter,
        the fine wisps gone. Through the jump (presents 985, 986, 987) the fog keeps its place. Cost: not measured.
      - Not done: 1024 texels in big mode. The flag must be on before the game makes the simulation's targets; the code
        that makes them is not found.
    - Another session's `triforce-tools\survivors_tiles\mountain\load_stage.ps1` copies the settings file into
      `triforce-work\<stage>_mod_backup\root\` at a load and copies it back at `-Restore`. A restore put
      `terrain_center=2` back on 2026-12-15 (20:57 and about 21:29). The line is 3 again in the settings file and in
      the copy in `dm_v08_mod_backup`.
    - **The ground still changes shape and texture at the jump** (user, 2026-12-15, frames `shots_every13` 940 and 941,
      the ledge edges marked: "its clearly the ground"). The same-detail tiles are in the mod, so what differs is the
      patch size (and with it the tile size a patch reads):
      - Rule (wiki `terrain-detail.md`; log `survivors: scroll nodes` with `TRIFORCE_SURVIVORS_SCROLL_NODES=1`, run
        `plain_center1_1`): a patch of side S splits in 4 when the centre is nearer to its square than 1.125 x S x the
        scale. verified against 3 node counts (133 with the centre at Link, 165 with it at x, z 0, 693 at scale 4).
      - From the rule, with the centre at x, z 0 (`terrain_center=2`): at x 187.5 Link stands on 62.5 m patches, at
        x -62.5 on 31.25 m patches. from the rule, not logged.
      - Scale 8 draws no ground: the node list holds 1152 pointers (patch part `+0xa4`), scale 8 needs 1317. from the
        rule and the dump.
      - Run `plain_center1_1`, `terrain_center=1` (the centre follows Link): **worse.** The user saw the whole level
        change many times ("it wasnt nearly so bad before"). Log: 15.6 m patches under Link before the jump, 125 m
        patches at the new place in the jump's update and the 2 after it, 15.6 m from the third. Do not use
        `terrain_center=1` with the scroll (the note of 2026-12-03 said the same: the floor flickers). The game window
        was closed at present 1039; no crash. The setting is back at 2.
      - Test (2026-12-15, the user's pick, the one ground test): `terrain_center=3`, one patch size and one tile size
        over the whole map. `terrain_feet` (`host/survivors_scroll.c`) puts the centre 10000 m from the map (+x); the
        patch scale is 200 (from the rule: every 62.5 m patch splits, no 31.25 m patch does); the tile distance is
        x 75. `TRIFORCE_SURVIVORS_UNIFORM=far,patch,tile,y` changes the numbers for one run. `survivors: scroll tiles`
        (same switch) logs the kept tiles by size from the tile set's bit list.
      - Run `plain_uni1_1` (`terrain_center=3` in the settings file, build of 2026-12-15 20:15): crossed, no crash.
        - Log, before the jump, in its update and 1 to 90 updates after: 341 nodes (1, 4, 16, 64, 256 of 31.25 m, none
          smaller), 31.25 m under all 81 points round Link; tiles kept 1 of 500 m, 4 of 250 m, none of 125 m or 62.5 m;
          TerrainView +0x37 3, +0x39 0. **One patch size and one tile size over the whole map.** verified (log).
        - The tile distance x 75 loads no 125 m tile (so the tile rule is not "tile middle nearer than 750 / 2^level").
          The same-detail tiles hold one picture at every size, so 250 m tiles are enough here.
        - Frames `shots_uni1` (the jump's frame is 965, from the fog's one-frame dip): top strip (x 170..850, y 0..120)
          green 81.3 -> 79.9 -> 79.8, roughness 39.8 -> 39.9 -> 41.5 (run `every13`: green 81.9 -> 75.9, roughness
          45.5 -> 33.6, and it stayed). The ledge and the grass keep their shape in 964, 965, 966 (scratchpad picture
          `uni1_jump_964_965_966.png`). measured; the user accepted the ground (2026-12-15: "ok great").
        - **The fog is unchanged in this run:** gone in frame 965 (middle blue 52.2 -> 32.8 -> 49.1), back in 966 in
          another pattern. Changed later the same day: the floor fog entry above (run `plain_fluid2_1`).
        - **Side effect: more plants.** Ferns and branches are drawn near Link that run `every13` did not draw at the
          same places (pictures `cmp_walk_every13_uni1.png`, `uni1_montage.png`); they cover part of the top-down view.
          What rule hid them before: not known (earlier, with the old centre, the user saw "no trees or other bigger
          vegitation on the cliffs", `notes\ghidra\baked-light.md`).
        - Cost: 1014 patch pool entries used (run `every13`: 377). Frame time: not measured.
        - To go back: `terrain_center=2` in `triforce-game\Hyrule Survivors\triforce_survivors.ini` (read again while
          the game runs).
    - Diagnostic kept for now: `TRIFORCE_SURVIVORS_SCROLL_FINDVIEW=1` (once, 1.5 m before a line: every stored copy of the
      drawn view in guest memory, about 3.5 s; run `plain_find1_1`).
  - Not the cause: `AppearVisibleFadeTime` / `IsEnableModelAlphaFadeIn` / `FadeFrame` are in no data file; the rock's
    actor pack, its map entry, `GameBancParam` and `WorldMgr/WorldParam/LostWood_Child` have no fade or range value.
    The rock's draw lists are made at load by `0x70004358a0` (model setup), not each frame.
  - Tool: `triforce-tools\build_scroll_test.ps1 -Tag <t> [-NoBuild]` builds, runs the scroll test, and writes the log
    lines to `triforce-work\scroll_test\DONE_<t>.txt` (wait for that file).
  - **What works now** (2026-12-10; keep these):
    - fix 4 twins (`survivors_props.c`): no scattered prop near Link is removed or made at a scroll (run `plain_twins_1`).
    - Camera hold at the scroll (`survivors_scroll.c`, `TRIFORCE_SURVIVORS_SCROLL_NO_CAMHOLD` turns it off): no frame
      drawn from 250 m back.
    - `Game/BakeSceneLayerConfig/LostWood_Child` `LoadDistance` 1000 on all 4 cells (mod file, made by
      `survivors_tiles\set_bake_cells.py LostWood_Child 1000`): the rocks no longer go black at a scroll (user,
      2026-12-10). They still vanish for about 12 presents: open.
    - Logs kept for this work: `survivors: scroll actors` (`survivors_scroll.c`), the draw watch's per-present texture
      counts (`scroll_watch.h`), `RX_VK_SCROLL_TEX=<program keys>` (`vk_draw.cpp`).
  - Played with fix 4 (user, 2026-12-10): "still reloading". The user: the **rocks** lose their light at the edge;
    trees and other props keep theirs. Rocks are lit by the light-map pictures (`RBake_Scene_<Scene>_G_x_z_*`, 4 cells
    split at x 0 and z 0, wiki `baked-light.md`); trees by the probes.
  - Ruled out for the black rocks (each by a run's log, 2026-12-10):
    - Props remade near Link: run `plain_twins_1`, 0 remade (fix 4).
    - Stage actors streamed: run `plain_actors_1` (log `survivors: scroll actors`): of the actors within 60 m of Link's
      new place, 0 gone and 0 `Land_` new in 2 s; only Navi, cameras, weapons and insects new.
    - Light-map files loaded again: the game reads the 4 `LostWood_Child_G_*` bkres and their `RBake` pictures once,
      at the level's load (play log `logs\triforce_log_round5_user.txt` lines 168725-168923), never at a scroll.
    - `IsEnableBakeTextureLOD` (GameBancParam, read at `0x700081c6e0` and `0x700120855c`, stored at +0x350 of the
      scene settings): set false by `survivors_tiles\set_bake_lod.py` (backup `.before_bakelod`, `on` undoes it). Run
      `plain_bakelod_1`: the same passes stop; user: "still flashing and reloading". The key is still set.
    - The bake write-back in `vk_texture.cpp` (`bakescan.h`): ground normal maps only.
    - Earlier: occlusion counts, camera cut and hold, pipelines not ready, terrain centre, light-file split.
  - Seen in every run since round 11: at the scroll these GPU passes stop for 11 to 15 presents, then come back:
    dispatch `011c42ce93f8ec7f` (2560 x 1440), draws `46c14f8ee79c5349`, `310e017268637a16`, `2cf34ce7fd88b7d8`
    (into the 2560 x 1440 scene colour, format 122, with depth). What they draw: **not known**.
  - Our renderer's textures ruled out (run `plain_texcount_1`, 2026-12-10, `scroll_watch.h` per-present counts): at the
    scroll 10 textures made in the first present, then 0; 0 new textures left for later (stand-in); 0 uploads. So the
    passes that stop are the game's choice, not missing pictures.
  - `BakeLoadMgr`: `0x70032b4720` only registers the managers' names (`_INIT_8310`); its record `0x7004e6cc40` is
    written there only. Dead end.
  - Lead (2026-12-10): the 3072 x 3072 depth passes (dispatches `7fb53ed102dd9908`, `1edcebcbdef49f2d`,
    `5dfe4c526b9124e9`, draw `507e946d64f2d55e`) drop at the scroll and build back over about 45 presents, as long as
    the rocks stay black. Wiki `camera-view-render.md`: views 5 and up are the shadow cascades (`main+0x3394d0`). That
    these passes are those cascades, and that the rocks read them: **not verified**.
  - `main+0x3394d0` (shadow views, `build\ghidra\proj_shadow.c`) only places the cascade views each frame; no rebuild
    over frames in it.
  - Try (2026-12-10, `survivors_scroll.c` `scroll_prev_cameras`, on unless `TRIFORCE_SURVIVORS_SCROLL_PREV=0`): at a
    250 m scroll, last frame's cameras are moved by the scroll too: the scene record's `+0x2f50` block (3x4 view at
    `+0xa8`) and the controller's `+0x228` / `+0x268` (wiki: last two view matrices, "Reprojection"). Logs `survivors:
    scroll prev cameras` at the scroll and 4 updates on. Run `plain_prev_1`: the scene's last eye moved 186.9 to -63.1
    and held, the same passes stopped for 12 presents, user: "still flashing". Ruled out. The controller's `+0x228` and
    `+0x268` held no matrices in this game (huge values and NaN). The try is taken out.
  - Also dead ends (2026-12-10): `LocationalLightScenePlacement/LostWood_Child` is empty (no placed lights);
    `IsPlayerWarpFirstFrame` (`0x70005ac7d0`) is an event (cutscene) setting. String search
    `build\ghidra\jumpwait_strings_2026-12-10.txt` also lists `nvnDlssParametersSetHistoryReset` (in `0x700129e290`).
  - **verified** (run `plain_tex_1`, `RX_VK_SCROLL_TEX` in `vk_draw.cpp`: the textures a program samples): draws
    `46c14f8ee79c5349` and `310e017268637a16` sample the light maps: bindings 16-18 = one BC5 picture (format 141,
    `d0_t0`) and two 3-layer BC7 pictures (formats 143, 145, `uf3`, `un3`). Two cells' sets: textures #292-#294
    (1032 x 3072, 516 x 1536) and #576-#578 (3056 x 1360, 1528 x 680), the second made at the scroll (10 textures made
    in its first present). So these are the rocks' baked light, and the game makes the other cell's light maps only
    when the camera is in it, and skips those draws for 12 presents.
  - Correction: our renderer makes a texture at its first use by a draw, so "made at the scroll" means first drawn
    then, not loaded then.
  - Ruled out (run `plain_cells_1`): `Game/BakeSceneLayerConfig/LostWood_Child` all 4 cells `LoadDistance` 1000 (game:
    0; other scenes use 250-1000) by `survivors_tiles\set_bake_cells.py` (arg 0 removes the mod file): the file loaded,
    the draws still stopped for 13 presents. `IsEnableBakeTextureLOD` set back to the game default.
    User, watching that run: "they didnt go black that time but they did disappear and come back for a few frames".
    So `LoadDistance` 1000 removes the black; kept (2026-12-10). Left: the rock draws (`46c14f8ee79c5349`,
    `310e017268637a16`) are not drawn for 12 presents after the scroll.
  - Occlusion counts ruled out for the vanish: run `plain_occoff_1` (`RX_VK_OCC_QUERY=0`) has the same 12-present gap
    in both rock draws.
  - Read (2026-12-10, `build\ghidra\bakecfg_2026-12-10.c`): a `BakeSceneLayerConfig` grid entry holds `LoadDistance`
    at +0x38 (float), `X` at +0x3c, `Z` at +0x40; readers `0x7002ce2af0`, `0x7002ce2de0`, `0x7002ce19f0`,
    `0x7002ce1670` (reflection, from vtables at `0x7004b38d78`..`0x7004b39010`). The code that uses +0x38: not found yet.
  - Read (2026-12-10, `build\ghidra\bakescene_fn_2026-12-10.txt`, no Ghidra function: starts at `0x700081fba0`,
    a virtual method, pointer at `0x7004ba09f0`): the bake scene's per-frame light-map streaming. `this` (x27):
    `+0x2a0` == 2 grid mode; `+0x130` -> `+0x150` the GameBancParam (`+0x350` `IsEnableBakeTextureLOD`, `+0x395` set in
    this file). From the camera's x, z it works out the 125 m block (`+0x2a4` x, `+0x2a8` z; 7 m margin each way) and a
    1000 m block (`+0x2ac`, `+0x2b0`), and a window of 3 blocks (LOD on) or 4 (LOD off). Stores them at
    `0x7000820104`..`0x7000820120` (`+0x2b4` = 1). Calls the setup `0x7000825540` again at `0x7000820970`. Lost Woods'
    cells are 125 m (x and z -125..125, split at 0), so a 250 m scroll moves the camera's block by 2 and every cell's
    detail changes; the rock draws read 1032 x 3072 pictures before, 3056 x 1360 after (run `plain_tex_1`).
    Walking moves one block at a time. That this is the 12-present gap: **not verified** (needs a per-frame log of
    `+0x2a4`..`+0x2b0`; the object's address is not known to host code yet).
  - Open: what game code issues draws `46c14f8ee79c5349` / `310e017268637a16` (not indirect: the CPU decides) and why
    it leaves them out for 12 presents after a 250 m move.
- Scripts: `D:\Games\Emulators\triforce-tools\survivors_tiles\` (run with the tools' Python, which has zstandard):
  `make_tiletest.py` (pictures), `sink_coarse.py` (coarse LODs under the floor; `finest_only.py` drops them: no ground), `make_collision.py` (collision), `tile_grid.py` (grid and lift), `tscb_lib.py`,
  `hktag.py`, `mesh_decode.py`, `tile_match.py`, `zsdic.py`.
- Test mod: `triforce-game\mods\survivors-tiletest\` (on). Rename the folder to `_survivors-tiletest` to turn it off.

### 6. Smaller items

- Sword looks: the Kokiri Sword as the basic attack; the Master Sword (now drawn) as an upgrade.
- Better attack animation: play the top half of the game's real sword animations on Link's upper body while his legs
  keep walking. Hard.
- Enemy flinch on a hit that does not kill (the game's own hit reaction). Needs research in the damage code.
- Verify the game's sword trail (`Blur_Default`).

### Prop collision: each prop's own shape (gen_v31_hand5, 2026-12-10)

- hand3 (height-grid spread) failed in play: collision too big, Link stuck. hand4 (capped raise) is not tested and is set aside.
- How the game gives its placed props collision (verified from the files): every original Lost Woods actor has
  `Phive.Placement.ID`, and the same 8-byte ID is in the original `LostWood_Child_X0_Z0.bphsc` (Land_Kokiri_Rock_B_04,
  ID 0xab71b7866c936468, at offsets 125672 and 160848). The shapes are baked into the level's StaticCompound file.
  Our dressed actors have no `Phive` field, and our bphsc holds only the floor, so our props had no collision.
- Each kind's own shape: `romfs/Phive/Shape/Dcc/<kind>__Physical.Nin_Ounce_NVN2.bphsh.zs` (a mesh, same layout as the
  floor's mesh sections; `make_collision.Ground(data, 0)` reads it), else `__StairSlope`, else the `Box` list in the
  pack's `ShapeParam` (Prop_A_13, A_14, A_19).
- `make_gen_collision.py` with `GC_PROPS=<kinds file> GC_BANC=<Dynamic bcett>` adds each prop's shape at its place,
  rotation and scale as an extra mesh section (boxes rebuilt from the moved faces). hand5: hand2 floor plus 78 kinds,
  398 props a period, 2837 shapes, 30 MB file. Pillar Rubble_A_02 at (44, 100.2) reads back x 43.0..45.0, y 99.9..103.8.
- Checked against the game's own baked props (Sacred Forest Meadow Child, 4 bphsc parts): a baked prop is a 64-byte row
  in section 12: quaternion (x, y, z, w) +0x00, place +0x10, scale +0x20, shape number (low 16 bits) +0x2c. Section 1
  maps the stage's `Phive.Placement.ID` to its shape numbers (one per shape: Rock_B_04 has 2). Of 1340 placed
  `Land_SacredForest_*` props, the row's place equals the stage file's Translate, its scale equals Scale, and its turn
  equals my turn rule (rot_mat of make_dress_real.py) within 0.01. The baked ruins use the same points as their pack's
  `__Physical` bphsh.
- The game bakes every shape the kind's ControllerSetParam lists (StairStep and StairSlope too, verified for
  Land_Kokiri_Rock_B_04 and FieldProp_A_34 in Lost Woods). `make_gen_collision.py` now reads that list from the pack
  (`pack_shape_list`), mesh and Box. `GC_PROPS=all` takes every placed kind that has a shape: 123 kinds, 992 props a
  period, 9653 pieces, 42 MB. The top tree reaches all 9653 pieces (read back).
- Not tested in the game by me (the user tests). The copy loaded in triforce-game is the older hand5 (78 kinds).

### Frame rate pass, Lost Woods (2026-12-16)

Measured with `triforce-tools\perf_run.ps1 -Tag <name>` (starts the `lostwoods` save, Link stands 10 s then walks left and
right; `-Enemies` keeps the waves on; `-Env 'HOS_PROFILE=10;HOS_SAMPLE_ALL=<file>'` samples every thread while Link walks).
Results in `triforce-work\perf\<name>` (`triforce_log.txt`, `frames.csv`, `marks.txt`).

| run | build | enemies | fps while walking | frame time, mean / 95th |
|---|---|---|---|---|
| `base1` | commit `586edd1` | off | 48.6 | 20.7 / 23.8 ms |
| `opt1` | with the change below | off | 59.7 (the 60 cap) | 16.8 / 19.7 ms |
| `enem1` | with the change, profiler on | on, first minute | 53 to 60 | not taken |

- Cause found in the profile of `prof1`: `build_descriptors` (`gpu/vk/vk_draw.cpp`) called `getenv("RX_VK_SCROLL_TEX")` once
  for each texture binding of each draw (about 1500 draws a frame). 14.3% of the render thread's samples were in that call,
  and 7.0% more waited in it. The scroll commit added it as a test aid.
- Change: the value is read once into a static. The other lookups the scroll commit added run once a present, once a
  scroll, or behind a switch that is read once; none was in the profile's hot list.
- After the change (`enem1`): the render thread runs 43% of the time and waits for the game's commands 24.5% of the time.
  No Survivors hook is in the 60 hottest functions of `sead::MainThread` or `BaseProcExecutor0`.
- Not measured: a late wave with many enemies, the cost of `terrain_center=3` against 2, the x3 moss setting.
